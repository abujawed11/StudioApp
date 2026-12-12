#pragma once

// Strong time types.
//
// Internal resolution is the "flick": 1/705,600,000 s. Every common video rate
// (23.976, 24, 25, 29.97, 30, 48, 50, 59.94, 60, 90, 100, 120, 144, 240 fps) and
// audio rate (8/16/22.05/24/32/44.1/48/88.2/96/176.4/192 kHz) has an exact
// integer frame/sample duration in flicks. int64 flicks cover about ±414 years.
//
// - Duration: a signed length of time.
// - TimePoint<Domain>: a position on one clock/axis. Points from different domains
//   (timeline, source media, capture clock) cannot be mixed by accident.
// - TimeRange<Domain>: half-open interval [start, end).
// - FrameIndex / SampleIndex: positions counted in frames or samples.
//
// Source timestamps in other timebases (FFmpeg streams, QPC) enter through
// Duration::fromTicks() with an explicit rounding mode. Arithmetic throws
// std::overflow_error instead of wrapping.

#include "studio/core/Rational.h"

#include <compare>
#include <cstdint>
#include <optional>

namespace studio::core {

inline constexpr std::int64_t kFlicksPerSecond = 705'600'000;

namespace detail {
[[nodiscard]] std::int64_t checkedAdd(std::int64_t a, std::int64_t b);
[[nodiscard]] std::int64_t checkedSub(std::int64_t a, std::int64_t b);
[[nodiscard]] std::int64_t checkedMul(std::int64_t a, std::int64_t b);
}  // namespace detail

class Duration {
public:
    constexpr Duration() noexcept = default;

    [[nodiscard]] static constexpr Duration fromFlicks(std::int64_t flicks) noexcept {
        Duration d;
        d.flicks_ = flicks;
        return d;
    }
    [[nodiscard]] static Duration fromSeconds(std::int64_t seconds);
    [[nodiscard]] static Duration fromMilliseconds(std::int64_t milliseconds);
    // `ticks` counted in `timebase` (seconds per tick), e.g. an FFmpeg pts.
    [[nodiscard]] static Duration fromTicks(std::int64_t ticks, Rational timebase,
                                            Rounding rounding = Rounding::NearestHalfAwayFromZero);

    [[nodiscard]] constexpr std::int64_t flicks() const noexcept { return flicks_; }
    [[nodiscard]] std::int64_t toTicks(Rational timebase, Rounding rounding) const;
    // For display and UI geometry only; never store the result.
    [[nodiscard]] double toSecondsApprox() const noexcept;

    friend constexpr auto operator<=>(const Duration&, const Duration&) noexcept = default;

    friend Duration operator+(Duration a, Duration b) { return fromFlicks(detail::checkedAdd(a.flicks_, b.flicks_)); }
    friend Duration operator-(Duration a, Duration b) { return fromFlicks(detail::checkedSub(a.flicks_, b.flicks_)); }
    friend Duration operator*(Duration a, std::int64_t k) { return fromFlicks(detail::checkedMul(a.flicks_, k)); }
    Duration operator-() const { return fromFlicks(detail::checkedSub(0, flicks_)); }
    Duration& operator+=(Duration o) { return *this = *this + o; }
    Duration& operator-=(Duration o) { return *this = *this - o; }

private:
    std::int64_t flicks_ = 0;
};

template <class Domain>
class TimePoint {
public:
    constexpr TimePoint() noexcept = default;

    [[nodiscard]] static constexpr TimePoint fromFlicks(std::int64_t flicks) noexcept {
        TimePoint t;
        t.flicks_ = flicks;
        return t;
    }
    [[nodiscard]] static constexpr TimePoint fromOffset(Duration sinceOrigin) noexcept {
        return fromFlicks(sinceOrigin.flicks());
    }
    [[nodiscard]] static constexpr TimePoint origin() noexcept { return {}; }

    [[nodiscard]] constexpr std::int64_t flicks() const noexcept { return flicks_; }
    [[nodiscard]] constexpr Duration sinceOrigin() const noexcept { return Duration::fromFlicks(flicks_); }

    friend constexpr auto operator<=>(const TimePoint&, const TimePoint&) noexcept = default;

    friend TimePoint operator+(TimePoint t, Duration d) { return fromFlicks(detail::checkedAdd(t.flicks_, d.flicks())); }
    friend TimePoint operator-(TimePoint t, Duration d) { return fromFlicks(detail::checkedSub(t.flicks_, d.flicks())); }
    friend Duration operator-(TimePoint a, TimePoint b) { return Duration::fromFlicks(detail::checkedSub(a.flicks_, b.flicks_)); }
    TimePoint& operator+=(Duration d) { return *this = *this + d; }
    TimePoint& operator-=(Duration d) { return *this = *this - d; }

private:
    std::int64_t flicks_ = 0;
};

struct TimelineDomain;  // position on the edited project timeline
struct SourceDomain;    // position inside a source media file
struct CaptureDomain;   // shared recording-session clock

using TimelineTime = TimePoint<TimelineDomain>;
using SourceTime = TimePoint<SourceDomain>;
using CaptureTime = TimePoint<CaptureDomain>;

// Half-open interval [start, end). An empty range contains nothing and overlaps nothing.
template <class Domain>
class TimeRange {
public:
    using Point = TimePoint<Domain>;

    // Throws std::invalid_argument if end < start.
    TimeRange(Point start, Point end) : start_(start), end_(end) { validate(); }

    [[nodiscard]] static TimeRange fromStart(Point start, Duration length) { return TimeRange(start, start + length); }

    [[nodiscard]] constexpr Point start() const noexcept { return start_; }
    [[nodiscard]] constexpr Point end() const noexcept { return end_; }
    [[nodiscard]] Duration duration() const { return end_ - start_; }
    [[nodiscard]] constexpr bool empty() const noexcept { return start_ == end_; }

    [[nodiscard]] constexpr bool contains(Point t) const noexcept { return start_ <= t && t < end_; }
    [[nodiscard]] constexpr bool overlaps(const TimeRange& o) const noexcept {
        return !empty() && !o.empty() && start_ < o.end_ && o.start_ < end_;
    }
    [[nodiscard]] std::optional<TimeRange> intersection(const TimeRange& o) const {
        if (!overlaps(o)) {
            return std::nullopt;
        }
        return TimeRange(start_ < o.start_ ? o.start_ : start_, end_ < o.end_ ? end_ : o.end_);
    }

    friend constexpr bool operator==(const TimeRange&, const TimeRange&) noexcept = default;

private:
    void validate() const;

    Point start_;
    Point end_;
};

namespace detail {
[[noreturn]] void throwInvalidRange();
}

template <class Domain>
void TimeRange<Domain>::validate() const {
    if (end_ < start_) {
        detail::throwInvalidRange();
    }
}

using TimelineRange = TimeRange<TimelineDomain>;
using SourceRange = TimeRange<SourceDomain>;

// Frames per second as an exact rational (e.g. 30000/1001). Always positive.
class FrameRate {
public:
    // Throws std::invalid_argument unless num/den > 0.
    FrameRate(std::int64_t framesNum, std::int64_t framesDen);
    explicit FrameRate(Rational framesPerSecond);

    [[nodiscard]] Rational framesPerSecond() const noexcept { return fps_; }
    // Seconds per frame, usable as a timebase.
    [[nodiscard]] Rational frameDuration() const noexcept { return Rational(fps_.den(), fps_.num()); }
    // Rounded integer rate (30 for 29.97), for timecode digit counts and labels.
    [[nodiscard]] std::int64_t nominal() const noexcept;
    [[nodiscard]] double approx() const noexcept;

    friend bool operator==(const FrameRate&, const FrameRate&) noexcept = default;

private:
    Rational fps_;
};

struct FrameIndex {
    std::int64_t value = 0;
    friend constexpr auto operator<=>(const FrameIndex&, const FrameIndex&) noexcept = default;
};

struct SampleIndex {
    std::int64_t value = 0;
    friend constexpr auto operator<=>(const SampleIndex&, const SampleIndex&) noexcept = default;
};

// Offset of the start of frame `i` from time zero.
[[nodiscard]] Duration frameStart(FrameIndex i, FrameRate rate);
// Frame containing offset `t` (Rounding::Down), or the nearest frame boundary with another mode.
[[nodiscard]] FrameIndex frameAt(Duration t, FrameRate rate, Rounding rounding = Rounding::Down);

// sampleRate in Hz; throws std::invalid_argument if <= 0.
[[nodiscard]] Duration sampleStart(SampleIndex i, std::int64_t sampleRate);
[[nodiscard]] SampleIndex sampleAt(Duration t, std::int64_t sampleRate, Rounding rounding = Rounding::Down);

}  // namespace studio::core
