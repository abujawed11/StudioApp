#include "studio/core/Rational.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <stdexcept>

using studio::core::Rational;
using studio::core::Rounding;
using studio::core::rescale;

namespace {
const Rational kNtsc30{1001, 30000};  // 29.97 fps frame duration
const Rational kMicros{1, 1'000'000};
const Rational kNanos{1, 1'000'000'000};
const Rational kAudio48k{1, 48000};
const Rational kMpegTs{1, 90000};
}  // namespace

TEST(Rational, NormalizesSignAndGcd) {
    EXPECT_EQ(Rational(2, 4), Rational(1, 2));
    EXPECT_EQ(Rational(1, -2), Rational(-1, 2));
    EXPECT_EQ(Rational(-3, -9), Rational(1, 3));
    EXPECT_EQ(Rational(0, 5), Rational(0, 1));
    EXPECT_EQ(Rational(1, -2).den(), 2);
}

TEST(Rational, RejectsInvalidInput) {
    EXPECT_THROW(Rational(1, 0), std::invalid_argument);
    EXPECT_THROW(Rational(std::numeric_limits<std::int64_t>::min(), 1), std::invalid_argument);
}

TEST(Rescale, FractionalFrameRateRoundingModes) {
    // One frame at 29.97 fps is 33366.666... microseconds.
    EXPECT_EQ(rescale(1, kNtsc30, kMicros, Rounding::TowardZero), 33366);
    EXPECT_EQ(rescale(1, kNtsc30, kMicros, Rounding::Down), 33366);
    EXPECT_EQ(rescale(1, kNtsc30, kMicros, Rounding::Up), 33367);
    EXPECT_EQ(rescale(1, kNtsc30, kMicros, Rounding::NearestHalfAwayFromZero), 33367);
}

TEST(Rescale, NegativeValuesRoundInTheRequestedDirection) {
    EXPECT_EQ(rescale(-1, kNtsc30, kMicros, Rounding::TowardZero), -33366);
    EXPECT_EQ(rescale(-1, kNtsc30, kMicros, Rounding::Down), -33367);
    EXPECT_EQ(rescale(-1, kNtsc30, kMicros, Rounding::Up), -33366);
    EXPECT_EQ(rescale(-1, kNtsc30, kMicros, Rounding::NearestHalfAwayFromZero), -33367);
}

TEST(Rescale, HalfwayCasesRoundAwayFromZero) {
    const Rational half{1, 2};
    const Rational one{1, 1};
    EXPECT_EQ(rescale(5, half, one), 3);    // 2.5
    EXPECT_EQ(rescale(-5, half, one), -3);  // -2.5
    EXPECT_EQ(rescale(3, half, one), 2);    // 1.5
}

TEST(Rescale, ExactConversionsHaveNoRoundingError) {
    // 30000 NTSC frames = 1001 seconds exactly.
    EXPECT_EQ(rescale(30000, kNtsc30, Rational(1, 1), Rounding::TowardZero), 1001);
    EXPECT_EQ(rescale(48000, kAudio48k, kMpegTs, Rounding::TowardZero), 90000);
}

TEST(Rescale, LongDurations) {
    // 24 hours of 48 kHz audio expressed in nanoseconds.
    const std::int64_t samples = 24LL * 3600 * 48000;
    EXPECT_EQ(rescale(samples, kAudio48k, kNanos, Rounding::TowardZero), 24LL * 3600 * 1'000'000'000);
    // ~10 hours of NTSC frames -> 90 kHz ticks; one frame is exactly 3003 ticks.
    const std::int64_t frames = 1'078'920;
    EXPECT_EQ(rescale(frames, kNtsc30, kMpegTs, Rounding::TowardZero), frames * 3003);
}

TEST(Rescale, FrameToNanosecondRoundTripIsLossless) {
    for (std::int64_t frame = -1000; frame <= 200'000; ++frame) {
        const std::int64_t ns = rescale(frame, kNtsc30, kNanos);
        ASSERT_EQ(rescale(ns, kNanos, kNtsc30), frame) << "frame " << frame;
    }
}

TEST(Rescale, LargeIntermediateDoesNotOverflow) {
    // value * factor exceeds 64 bits, final result fits.
    // (2^62 - 1) * 3 / 2 = 6917529027641081854.5 -> rounds to ...855.
    const std::int64_t big = std::numeric_limits<std::int64_t>::max() / 2;
    EXPECT_EQ(rescale(big, Rational(3, 1), Rational(2, 1)), 6917529027641081855LL);
    EXPECT_EQ(rescale(big, Rational(3, 1), Rational(2, 1), Rounding::TowardZero), 6917529027641081854LL);
    EXPECT_EQ(rescale(std::numeric_limits<std::int64_t>::min(), Rational(1, 1), Rational(1, 1)),
              std::numeric_limits<std::int64_t>::min());
}

TEST(Rescale, ReportsOverflowAndInvalidTarget) {
    EXPECT_THROW((void)rescale(std::numeric_limits<std::int64_t>::max(), Rational(2, 1), Rational(1, 1)),
                 std::overflow_error);
    EXPECT_THROW((void)rescale(1, Rational(1, 1), Rational(0, 1)), std::invalid_argument);
    EXPECT_EQ(rescale(0, kNtsc30, kNanos), 0);
}
