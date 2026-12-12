// IDs, Result, cancellation.
#include "studio/core/Cancellation.h"
#include "studio/core/Id.h"
#include "studio/core/Result.h"

#include <gtest/gtest.h>

#include <atomic>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_set>

using namespace studio::core;

namespace {
struct ThingTag;
using ThingId = Id<ThingTag>;
}  // namespace

TEST(Uuid, GeneratesVersion4UniqueValues) {
    std::unordered_set<Uuid> seen;
    for (int i = 0; i < 10000; ++i) {
        const Uuid u = Uuid::generate();
        EXPECT_EQ(u.bytes()[6] >> 4, 4);
        EXPECT_EQ(u.bytes()[8] & 0xC0, 0x80);
        ASSERT_TRUE(seen.insert(u).second);
    }
}

TEST(Uuid, TextRoundTripAndStrictParsing) {
    const Uuid u = Uuid::generate();
    const std::string s = u.toString();
    ASSERT_EQ(s.size(), 36u);
    EXPECT_EQ(Uuid::parse(s), u);

    const auto known = Uuid::parse("123E4567-E89B-42D3-A456-426614174000");
    ASSERT_TRUE(known.has_value());
    EXPECT_EQ(known->toString(), "123e4567-e89b-42d3-a456-426614174000");

    EXPECT_FALSE(Uuid::parse("").has_value());
    EXPECT_FALSE(Uuid::parse("123e4567e89b42d3a456426614174000").has_value());
    EXPECT_FALSE(Uuid::parse("123e4567-e89b-42d3-a456-42661417400g").has_value());
    EXPECT_FALSE(Uuid::parse("{123e4567-e89b-42d3-a456-426614174000}").has_value());
    EXPECT_TRUE(Uuid{}.isNil());
}

TEST(Id, TypedWrapper) {
    const ThingId a = ThingId::generate();
    EXPECT_FALSE(a.isNil());
    EXPECT_EQ(ThingId::parse(a.toString()), a);
    EXPECT_NE(ThingId::generate(), a);
    EXPECT_TRUE(ThingId{}.isNil());
}

TEST(Result, ValueAndError) {
    Result<int> good = 42;
    ASSERT_TRUE(good.ok());
    EXPECT_EQ(good.value(), 42);
    EXPECT_THROW((void)good.error(), std::logic_error);

    Result<int> bad = Error{ErrorCode::NotFound, "missing.mp4"};
    ASSERT_FALSE(bad.ok());
    EXPECT_EQ(bad.error().code, ErrorCode::NotFound);
    EXPECT_THROW((void)bad.value(), std::logic_error);

    Result<void> v;
    EXPECT_TRUE(v.ok());
    Result<void> e = Error{ErrorCode::Cancelled, "stopped"};
    EXPECT_FALSE(e);
    EXPECT_EQ(toString(e.error().code), "Cancelled");

    Result<std::string> moved = std::string("abc");
    EXPECT_EQ(std::move(moved).value(), "abc");
}

TEST(Cancellation, DefaultTokenNeverCancels) {
    CancellationToken none;
    EXPECT_FALSE(none.isCancelled());
}

TEST(Cancellation, SourceCancelsWorkerOnAnotherThread) {
    CancellationSource source;
    const CancellationToken token = source.token();
    std::atomic<bool> started{false};
    std::atomic<long long> iterations{0};

    std::thread worker([&] {
        started = true;
        while (!token.isCancelled()) {
            ++iterations;
            std::this_thread::yield();
        }
    });
    while (!started) std::this_thread::yield();
    source.cancel();
    worker.join();

    EXPECT_TRUE(token.isCancelled());
    EXPECT_TRUE(source.isCancelled());
    // Copies share the state.
    const CancellationToken copy = token;
    EXPECT_TRUE(copy.isCancelled());
}
