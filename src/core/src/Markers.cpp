#include "studio/core/Markers.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>

namespace studio::core {

Result<void> MarkerSet::add(Marker marker) {
    if (find(marker.id) != nullptr) {
        return Error{ErrorCode::AlreadyExists, "marker id already present: " + marker.id.toString()};
    }
    const auto pos = std::upper_bound(markers_.begin(), markers_.end(), marker.time,
                                      [](TimelineTime t, const Marker& m) { return t < m.time; });
    markers_.insert(pos, std::move(marker));
    return {};
}

Result<Marker> MarkerSet::remove(MarkerId id) {
    const auto it = std::find_if(markers_.begin(), markers_.end(), [&](const Marker& m) { return m.id == id; });
    if (it == markers_.end()) {
        return Error{ErrorCode::NotFound, "marker not found: " + id.toString()};
    }
    Marker removed = std::move(*it);
    markers_.erase(it);
    return removed;
}

const Marker* MarkerSet::find(MarkerId id) const noexcept {
    const auto it = std::find_if(markers_.begin(), markers_.end(), [&](const Marker& m) { return m.id == id; });
    return it == markers_.end() ? nullptr : &*it;
}

namespace {

class AddMarkerCommand final : public Command {
public:
    AddMarkerCommand(MarkerSet& set, Marker marker) : set_(set), marker_(std::move(marker)) {}

    std::string label() const override { return "Add Marker"; }
    Result<void> apply() override { return set_.add(marker_); }
    void revert() override {
        if (!set_.remove(marker_.id).ok()) {
            throw std::logic_error("AddMarkerCommand::revert: marker missing");
        }
    }

private:
    MarkerSet& set_;
    Marker marker_;
};

class RemoveMarkerCommand final : public Command {
public:
    RemoveMarkerCommand(MarkerSet& set, MarkerId id) : set_(set), id_(id) {}

    std::string label() const override { return "Delete Marker"; }
    Result<void> apply() override {
        auto r = set_.remove(id_);
        if (!r.ok()) return r.error();
        removed_ = std::move(r).value();
        return {};
    }
    void revert() override {
        if (!removed_ || !set_.add(*removed_).ok()) {
            throw std::logic_error("RemoveMarkerCommand::revert: cannot restore marker");
        }
        removed_.reset();
    }

private:
    MarkerSet& set_;
    MarkerId id_;
    std::optional<Marker> removed_;
};

}  // namespace

std::unique_ptr<Command> makeAddMarkerCommand(MarkerSet& set, Marker marker) {
    return std::make_unique<AddMarkerCommand>(set, std::move(marker));
}

std::unique_ptr<Command> makeRemoveMarkerCommand(MarkerSet& set, MarkerId id) {
    return std::make_unique<RemoveMarkerCommand>(set, id);
}

}  // namespace studio::core
