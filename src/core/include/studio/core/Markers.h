#pragma once

// Timeline markers: the first piece of editable document data, used to
// exercise the command/undo pipeline end to end. Persisted with the project
// from Phase 6.

#include "studio/core/Command.h"
#include "studio/core/Id.h"
#include "studio/core/Result.h"
#include "studio/core/Time.h"

#include <memory>
#include <string>
#include <vector>

namespace studio::core {

struct MarkerTag;
using MarkerId = Id<MarkerTag>;

struct Marker {
    MarkerId id;
    TimelineTime time;
    std::string label;

    friend bool operator==(const Marker&, const Marker&) = default;
};

class MarkerSet {
public:
    // Error AlreadyExists if a marker with the same id is present.
    Result<void> add(Marker marker);
    // Returns the removed marker, or NotFound.
    Result<Marker> remove(MarkerId id);

    [[nodiscard]] const Marker* find(MarkerId id) const noexcept;
    // Sorted by time; markers at equal times keep insertion order.
    [[nodiscard]] const std::vector<Marker>& markers() const noexcept { return markers_; }
    [[nodiscard]] std::size_t size() const noexcept { return markers_.size(); }
    [[nodiscard]] bool empty() const noexcept { return markers_.empty(); }

    friend bool operator==(const MarkerSet&, const MarkerSet&) = default;

private:
    std::vector<Marker> markers_;
};

[[nodiscard]] std::unique_ptr<Command> makeAddMarkerCommand(MarkerSet& set, Marker marker);
[[nodiscard]] std::unique_ptr<Command> makeRemoveMarkerCommand(MarkerSet& set, MarkerId id);

}  // namespace studio::core
