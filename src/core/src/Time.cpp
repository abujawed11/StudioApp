#include "studio/core/Time.h"

#include <limits>
#include <stdexcept>

namespace studio::core {
namespace detail {

namespace {
constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
}  // namespace

std::int64_t checkedAdd(std::int64_t a, std::int64_t b) {
    if ((b > 0 && a > kMax - b) || (b < 0 && a < kMin - b)) {
        throw std::overflow_error("time arithmetic overflow (add)");
    }
    return a + b;
}

std::int64_t checkedSub(std::int64_t a, std::int64_t b) {
    if ((b < 0 && a > kMax + b) || (b > 0 && a < kMin + b)) {
        throw std::overflow_error("time arithmetic overflow (subtract)");
    }
    return a - b;
}

std::int64_t checkedMul(std::int64_t a, std::int64_t b) {
    if (a == 0 || b == 0) {
        return 0;
    }
    // rescale() already does exact 128-bit multiplication with overflow checks.
    return rescale(a, Rational(b, 1), Rational(1, 1), Rounding::TowardZero);
}

void throwInvalidRange() {
    throw std::invalid_argument("TimeRange: end is before start");
}

}  // namespace detail

namespace {
const Rational kFlickTimebase{1, kFlicksPerSecond};
}

Duration Duration::fromSeconds(std::int64_t seconds) {
    return fromFlicks(detail::checkedMul(seconds, kFlicksPerSecond));
}

Duration Duration::fromMilliseconds(std::int64_t milliseconds) {
    return fromFlicks(detail::checkedMul(milliseconds, kFlicksPerSecond / 1000));
}

Duration Duration::fromTicks(std::int64_t ticks, Rational timebase, Rounding rounding) {
    return fromFlicks(rescale(ticks, timebase, kFlickTimebase, rounding));
}

std::int64_t Duration::toTicks(Rational timebase, Rounding rounding) const {
    return rescale(flicks_, kFlickTimebase, timebase, rounding);
}

double Duration::toSecondsApprox() const noexcept {
    return static_cast<double>(flicks_) / static_cast<double>(kFlicksPerSecond);
}

FrameRate::FrameRate(std::int64_t framesNum, std::int64_t framesDen) : FrameRate(Rational(framesNum, framesDen)) {}

FrameRate::FrameRate(Rational framesPerSecond) : fps_(framesPerSecond) {
    if (fps_.num() <= 0) {
        throw std::invalid_argument("FrameRate must be positive");
    }
}

std::int64_t FrameRate::nominal() const noexcept {
    return (fps_.num() + fps_.den() / 2) / fps_.den();
}

double FrameRate::approx() const noexcept {
    return static_cast<double>(fps_.num()) / static_cast<double>(fps_.den());
}

Duration frameStart(FrameIndex i, FrameRate rate) {
    return Duration::fromTicks(i.value, rate.frameDuration());
}

FrameIndex frameAt(Duration t, FrameRate rate, Rounding rounding) {
    return FrameIndex{t.toTicks(rate.frameDuration(), rounding)};
}

namespace {
Rational sampleTimebase(std::int64_t sampleRate) {
    if (sampleRate <= 0) {
        throw std::invalid_argument("sample rate must be positive");
    }
    return Rational(1, sampleRate);
}
}  // namespace

Duration sampleStart(SampleIndex i, std::int64_t sampleRate) {
    return Duration::fromTicks(i.value, sampleTimebase(sampleRate));
}

SampleIndex sampleAt(Duration t, std::int64_t sampleRate, Rounding rounding) {
    return SampleIndex{t.toTicks(sampleTimebase(sampleRate), rounding)};
}

}  // namespace studio::core
