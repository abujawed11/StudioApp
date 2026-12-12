#pragma once

// Mapping between timeline time and horizontal widget pixels. Qt-free, so it
// can be unit-tested. Doubles are used only for screen geometry; positions
// that go back into the document are integer TimelineTime.

#include "studio/core/Time.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace studio::ui {

class TimelineViewport {
public:
    static constexpr double kMinPixelsPerSecond = 0.05;  // ~8 h across 1500 px
    static constexpr double kMaxPixelsPerSecond = 4000;  // ~130 px per frame at 30 fps

    [[nodiscard]] double pixelsPerSecond() const noexcept { return pps_; }
    void setPixelsPerSecond(double pps) noexcept { pps_ = std::clamp(pps, kMinPixelsPerSecond, kMaxPixelsPerSecond); }

    // Timeline time at x = 0. Never negative.
    [[nodiscard]] core::TimelineTime origin() const noexcept { return origin_; }
    void setOrigin(core::TimelineTime t) noexcept { origin_ = t < core::TimelineTime::origin() ? core::TimelineTime::origin() : t; }

    [[nodiscard]] double xFor(core::TimelineTime t) const noexcept {
        const double flicks = static_cast<double>(t.flicks()) - static_cast<double>(origin_.flicks());
        return flicks / static_cast<double>(core::kFlicksPerSecond) * pps_;
    }

    [[nodiscard]] core::TimelineTime timeAt(double x) const noexcept {
        const double offset = x / pps_ * static_cast<double>(core::kFlicksPerSecond);
        const double flicks = std::clamp(static_cast<double>(origin_.flicks()) + offset, 0.0, kMaxFlicksD);
        return core::TimelineTime::fromFlicks(std::llround(flicks));
    }

    [[nodiscard]] core::Duration visibleDuration(double widthPx) const noexcept {
        return core::Duration::fromFlicks(
            std::llround(std::max(0.0, widthPx) / pps_ * static_cast<double>(core::kFlicksPerSecond)));
    }

    // Zooms by `factor` keeping the time under pixel `x` fixed.
    void zoomAround(double x, double factor) noexcept {
        const core::TimelineTime anchor = timeAt(x);
        setPixelsPerSecond(pps_ * factor);
        const double anchorOffset = x / pps_ * static_cast<double>(core::kFlicksPerSecond);
        const double newOrigin = static_cast<double>(anchor.flicks()) - anchorOffset;
        setOrigin(core::TimelineTime::fromFlicks(std::llround(std::max(0.0, newOrigin))));
    }

    // Shows [0, end) across `widthPx`.
    void fit(core::TimelineTime end, double widthPx) noexcept {
        const double seconds = std::max(end.sinceOrigin().toSecondsApprox(), 1.0);
        setPixelsPerSecond(std::max(widthPx, 1.0) / seconds);
        setOrigin(core::TimelineTime::origin());
    }

    // Smallest "nice" ruler step whose spacing is at least `minPixels`.
    [[nodiscard]] static core::Duration majorTickStep(double pps, const core::FrameRate& rate, double minPixels) {
        const auto px = [&](core::Duration d) { return d.toSecondsApprox() * pps; };

        const std::int64_t nominal = rate.nominal();
        for (std::int64_t frames : {1, 2, 5, 10, 15}) {
            if (frames >= nominal || nominal % frames != 0) continue;
            const auto d = core::frameStart(core::FrameIndex{frames}, rate);
            if (px(d) >= minPixels) return d;
        }
        static constexpr std::array<std::int64_t, 13> kSeconds{1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600};
        for (std::int64_t s : kSeconds) {
            const auto d = core::Duration::fromSeconds(s);
            if (px(d) >= minPixels) return d;
        }
        std::int64_t hours = 2;
        while (px(core::Duration::fromSeconds(hours * 3600)) < minPixels && hours < (1LL << 20)) hours *= 2;
        return core::Duration::fromSeconds(hours * 3600);
    }

private:
    static constexpr double kMaxFlicksD = 9.0e18;  // below INT64_MAX, safe for llround

    double pps_ = 20.0;
    core::TimelineTime origin_;
};

}  // namespace studio::ui
