#include "studio/core/Timecode.h"

#include <cstdint>
#include <format>

namespace studio::core {

std::string formatTimecode(Duration t, FrameRate rate, bool includeFrames) {
    const bool negative = t.flicks() < 0;
    const std::uint64_t mag = negative ? 0ULL - static_cast<std::uint64_t>(t.flicks())
                                       : static_cast<std::uint64_t>(t.flicks());
    const auto perSecond = static_cast<std::uint64_t>(kFlicksPerSecond);
    const std::uint64_t totalSeconds = mag / perSecond;
    const auto fraction = static_cast<std::int64_t>(mag % perSecond);

    const std::uint64_t hours = totalSeconds / 3600;
    const std::uint64_t minutes = (totalSeconds / 60) % 60;
    const std::uint64_t seconds = totalSeconds % 60;

    std::string out = std::format("{}{:02}:{:02}:{:02}", negative ? "-" : "", hours, minutes, seconds);
    if (includeFrames) {
        const std::int64_t frame = frameAt(Duration::fromFlicks(fraction), rate, Rounding::Down).value;
        const int width = rate.nominal() > 100 ? 3 : 2;
        out += std::format(";{:0{}}", frame, width);
    }
    return out;
}

}  // namespace studio::core
