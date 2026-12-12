#include "studio/core/Command.h"
#include "studio/core/Markers.h"

#include <gtest/gtest.h>

#include <random>
#include <vector>

using namespace studio::core;

namespace {

TimelineTime at(std::int64_t ms) {
    return TimelineTime::fromOffset(Duration::fromMilliseconds(ms));
}

Marker marker(std::int64_t ms, std::string label = {}) {
    return Marker{MarkerId::generate(), at(ms), std::move(label)};
}

// Command over a plain int, with an optional failure.
class SetValue final : public Command {
public:
    SetValue(int& target, int value, bool fail = false) : target_(target), value_(value), fail_(fail) {}
    std::string label() const override { return "Set " + std::to_string(value_); }
    Result<void> apply() override {
        if (fail_) return Error{ErrorCode::InvalidArgument, "refused"};
        old_ = target_;
        target_ = value_;
        return {};
    }
    void revert() override { target_ = old_; }

private:
    int& target_;
    int value_;
    int old_ = 0;
    bool fail_;
};

}  // namespace

TEST(CommandHistory, UndoRedoRestoresState) {
    int v = 0;
    CommandHistory h;
    ASSERT_TRUE(h.execute(std::make_unique<SetValue>(v, 1)).ok());
    ASSERT_TRUE(h.execute(std::make_unique<SetValue>(v, 2)).ok());
    EXPECT_EQ(v, 2);
    EXPECT_EQ(h.undoLabel(), "Set 2");

    EXPECT_TRUE(h.undo());
    EXPECT_EQ(v, 1);
    EXPECT_EQ(h.redoLabel(), "Set 2");
    EXPECT_TRUE(h.undo());
    EXPECT_EQ(v, 0);
    EXPECT_FALSE(h.undo());

    EXPECT_TRUE(h.redo().ok());
    EXPECT_TRUE(h.redo().ok());
    EXPECT_EQ(v, 2);
    EXPECT_FALSE(h.redo().ok());
}

TEST(CommandHistory, NewCommandDiscardsRedoBranch) {
    int v = 0;
    CommandHistory h;
    (void)h.execute(std::make_unique<SetValue>(v, 1));
    (void)h.execute(std::make_unique<SetValue>(v, 2));
    h.undo();
    (void)h.execute(std::make_unique<SetValue>(v, 3));
    EXPECT_FALSE(h.canRedo());
    EXPECT_EQ(h.undoCount(), 2u);
    h.undo();
    EXPECT_EQ(v, 1);
}

TEST(CommandHistory, FailedCommandIsNotRecorded) {
    int v = 5;
    CommandHistory h;
    (void)h.execute(std::make_unique<SetValue>(v, 1));
    h.undo();
    const auto r = h.execute(std::make_unique<SetValue>(v, 9, /*fail=*/true));
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(v, 5);
    EXPECT_TRUE(h.canRedo());  // redo branch kept
    EXPECT_FALSE(h.canUndo());
}

TEST(CommandHistory, CleanStateTracking) {
    int v = 0;
    CommandHistory h;
    EXPECT_TRUE(h.isClean());
    (void)h.execute(std::make_unique<SetValue>(v, 1));
    EXPECT_FALSE(h.isClean());
    h.markClean();
    (void)h.execute(std::make_unique<SetValue>(v, 2));
    EXPECT_FALSE(h.isClean());
    h.undo();
    EXPECT_TRUE(h.isClean());
    h.undo();
    EXPECT_FALSE(h.isClean());
    // Branching away from the saved state makes it unreachable.
    (void)h.execute(std::make_unique<SetValue>(v, 7));
    EXPECT_FALSE(h.isClean());
    h.undo();
    EXPECT_FALSE(h.isClean());
}

TEST(CommandHistory, BoundedLimitDropsOldest) {
    int v = 0;
    CommandHistory h(3);
    for (int i = 1; i <= 5; ++i) (void)h.execute(std::make_unique<SetValue>(v, i));
    EXPECT_EQ(h.undoCount(), 3u);
    while (h.undo()) {
    }
    EXPECT_EQ(v, 2);  // states before the 3 kept commands are no longer reachable
    EXPECT_FALSE(h.isClean());
}

TEST(CommandHistory, NotifiesOnChange) {
    int v = 0;
    int calls = 0;
    CommandHistory h;
    h.setChangedCallback([&] { ++calls; });
    (void)h.execute(std::make_unique<SetValue>(v, 1));
    h.undo();
    (void)h.redo();
    h.markClean();
    h.clear();
    EXPECT_EQ(calls, 5);
}

TEST(MarkerSet, SortedInsertAndLookup) {
    MarkerSet set;
    const Marker a = marker(3000, "a");
    const Marker b = marker(1000, "b");
    const Marker c = marker(3000, "c");
    ASSERT_TRUE(set.add(a).ok());
    ASSERT_TRUE(set.add(b).ok());
    ASSERT_TRUE(set.add(c).ok());
    ASSERT_EQ(set.size(), 3u);
    EXPECT_EQ(set.markers()[0].label, "b");
    EXPECT_EQ(set.markers()[1].label, "a");  // equal times keep insertion order
    EXPECT_EQ(set.markers()[2].label, "c");

    EXPECT_EQ(set.add(a).error().code, ErrorCode::AlreadyExists);
    EXPECT_EQ(set.remove(MarkerId::generate()).error().code, ErrorCode::NotFound);
    ASSERT_NE(set.find(b.id), nullptr);
    EXPECT_EQ(set.find(b.id)->time, at(1000));
}

TEST(MarkerCommands, RandomSequencesUndoToIdenticalStates) {
    // Property-style: random add/remove/undo/redo; every undo returns to
    // exactly the recorded earlier state.
    std::mt19937 rng(12345);
    MarkerSet set;
    CommandHistory h(100'000);  // large enough that nothing is dropped
    std::vector<MarkerSet> states{set};  // states[i] = document after i applied commands

    for (int step = 0; step < 2000; ++step) {
        const int op = std::uniform_int_distribution<int>(0, 3)(rng);
        if (op == 0 || set.empty()) {
            ASSERT_TRUE(h.execute(makeAddMarkerCommand(set, marker(std::uniform_int_distribution<int>(0, 60000)(rng)))).ok());
            states.resize(h.undoCount());
            states.push_back(set);
        } else if (op == 1) {
            const auto& ms = set.markers();
            const auto id = ms[std::uniform_int_distribution<std::size_t>(0, ms.size() - 1)(rng)].id;
            ASSERT_TRUE(h.execute(makeRemoveMarkerCommand(set, id)).ok());
            states.resize(h.undoCount());
            states.push_back(set);
        } else if (op == 2) {
            if (h.undo()) ASSERT_EQ(set, states[h.undoCount()]);
        } else {
            if (h.canRedo()) {
                ASSERT_TRUE(h.redo().ok());
                ASSERT_EQ(set, states[h.undoCount()]);
            }
        }
    }
    while (h.undo()) {
    }
    EXPECT_TRUE(set.empty());
}

TEST(MarkerCommands, RemovingMissingMarkerFailsCleanly) {
    MarkerSet set;
    CommandHistory h;
    EXPECT_FALSE(h.execute(makeRemoveMarkerCommand(set, MarkerId::generate())).ok());
    EXPECT_FALSE(h.canUndo());
}
