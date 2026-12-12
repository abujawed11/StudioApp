#pragma once

// Human-readable time display.
//
// Format: [-]HH:MM:SS;FF. HH:MM:SS is wall-clock time, and FF is the index of the
// frame within that second (floor). At fractional rates such as 29.97 the
// frame field therefore runs 0..29, and the displayed clock never drifts from
// real time. This is not SMPTE drop-frame timecode; that is a separate,
// explicit feature if it is ever needed.

#include "studio/core/Time.h"

#include <string>

namespace studio::core {

[[nodiscard]] std::string formatTimecode(Duration t, FrameRate rate, bool includeFrames = true);

}  // namespace studio::core
