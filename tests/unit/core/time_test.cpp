#include "studio/core/Time.h"

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>
#include <type_traits>

using namespace studio::core;

namespace {
const FrameRate kFps30{30, 1};
const FrameRate kNtsc30{30000, 1001};
const FrameRate kNtsc24{24000, 1001};
const FrameRate kFps25{25, 1};
const FrameRate kNtsc60{60000, 1001};
}  // namespace

TEST(Duration, CommonFrameAndSampleRatesAreExactInFlicks) {
    for (const auto& rate : {kFps30, kNtsc30, kNtsc24, kFps25, kNtsc60, FrameRate(24, 1), FrameRate(50, 1),
                             FrameRate(60, 1), FrameRate(120, 1), FrameRate(144, 1), FrameRate(240, 1)}) {
        const Rational fd = rate.frameDuration();
        // frame duration * flicksPerSecond must be an integer
        EXPECT_EQ((fd.num() * kFlicksPerSecond) % fd.den(), 0) << rate.approx();
    }
    for (std::int64_t hz : {8000, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000, 176400, 192000}) {
        EXPECT_EQ(kFlicksPerSecond % hz, 0) << hz;
    }
}

TEST(Duration, ConstructionAndConversion) {
    EXPECT_EQ(Duration::fromSeconds(2).flicks(), 2 * kFlicksPerSecond);
    EXPECT_EQ(Duration::fromMilliseconds(1500), Duration::fromSeconds(3) - Duration::fromMilliseconds(1500));
    // 90 kHz MPEG timestamp -> flicks -> back is exact.
    const Rational mpeg{1, 90000};
    const auto d = Duration::fromTicks(123'456'789, mpeg);
    EXPECT_EQ(d.toTicks(mpeg, Rounding::TowardZero), 123'456'789);
    EXPECT_DOUBLE_EQ(Duration::fromMilliseconds(250).toSecondsApprox(), 0.25);
}

TEST(Duration, ArithmeticAndOverflow) {
    const auto a = Duration::fromSeconds(5);
    const auto b = Duration::fromSeconds(3);
    EXPECT_EQ(a + b, Duration::fromSeconds(8));
    EXPECT_EQ(b - a, Duration::fromSeconds(-2));
    EXPECT_EQ(-a, Duration::fromSeconds(-5));
    EXPECT_EQ(b * 4, Duration::fromSeconds(12));
    EXPECT_LT(b, a);

    const auto max = Duration::fromFlicks(std::numeric_limits<std::int64_t>::max());
    const auto min = Duration::fromFlicks(std::numeric_limits<std::int64_t>::min());
    EXPECT_THROW((void)(max + Duration::fromFlicks(1)), std::overflow_error);
    EXPECT_THROW((void)(min - Duration::fromFlicks(1)), std::overflow_error);
    EXPECT_THROW((void)(-min), std::overflow_error);
    EXPECT_THROW((void)(max * 2), std::overflow_error);
    EXPECT_THROW((void)Duration::fromSeconds(std::numeric_limits<std::int64_t>::max() / 1000), std::overflow_error);
}

TEST(TimePoint, DomainsAreDistinctTypes) {
    static_assert(!std::is_same_v<TimelineTime, SourceTime>);
    static_assert(!std::is_convertible_v<TimelineTime, SourceTime>);
    static_assert(!std::is_convertible_v<Duration, TimelineTime>);

    const auto t0 = TimelineTime::fromOffset(Duration::fromSeconds(10));
    const auto t1 = t0 + Duration::fromSeconds(2);
    EXPECT_EQ(t1 - t0, Duration::fromSeconds(2));
    EXPECT_EQ(t1 - Duration::fromSeconds(12), TimelineTime::origin());
    EXPECT_GT(t1, t0);
}

TEST(TimeRange, HalfOpenSemantics) {
    const auto at = [](std::int64_t s) { return TimelineTime::fromOffset(Duration::fromSeconds(s)); };
    const TimelineRange r(at(2), at(5));
    EXPECT_TRUE(r.contains(at(2)));
    EXPECT_FALSE(r.contains(at(5)));
    EXPECT_EQ(r.duration(), Duration::fromSeconds(3));

    const TimelineRange touching(at(5), at(8));
    EXPECT_FALSE(r.overlaps(touching));  // [2,5) and [5,8) share no instant
    EXPECT_FALSE(r.intersection(touching).has_value());

    const TimelineRange inner(at(4), at(10));
    ASSERT_TRUE(r.intersection(inner).has_value());
    EXPECT_EQ(*r.intersection(inner), TimelineRange(at(4), at(5)));

    const TimelineRange empty(at(3), at(3));
    EXPECT_TRUE(empty.empty());
    EXPECT_FALSE(empty.contains(at(3)));
    EXPECT_FALSE(r.overlaps(empty));

    EXPECT_THROW(TimelineRange(at(5), at(2)), std::invalid_argument);
    EXPECT_EQ(TimelineRange::fromStart(at(2), Duration::fromSeconds(3)), r);
}

TEST(FrameRate, ValidationAndNominal) {
    EXPECT_THROW(FrameRate(0, 1), std::invalid_argument);
    EXPECT_THROW(FrameRate(-30, 1), std::invalid_argument);
    EXPECT_THROW(FrameRate(30, 0), std::invalid_argument);
    EXPECT_EQ(kNtsc30.nominal(), 30);
    EXPECT_EQ(kNtsc24.nominal(), 24);
    EXPECT_EQ(kNtsc60.nominal(), 60);
    EXPECT_EQ(FrameRate(60, 2), kFps30);  // normalized
}

TEST(Frames, StartAndLookupAtFractionalRates) {
    // 29.97: frame 1 starts at 1001/30000 s exactly.
    EXPECT_EQ(frameStart(FrameIndex{1}, kNtsc30), Duration::fromTicks(1001, Rational(1, 30000)));
    // 30000 frames at 29.97 = 1001 s exactly.
    EXPECT_EQ(frameStart(FrameIndex{30000}, kNtsc30), Duration::fromSeconds(1001));

    // Every instant inside a frame maps back to that frame.
    for (std::int64_t f = -50; f < 5000; ++f) {
        const auto start = frameStart(FrameIndex{f}, kNtsc30);
        const auto next = frameStart(FrameIndex{f + 1}, kNtsc30);
        ASSERT_EQ(frameAt(start, kNtsc30).value, f);
        ASSERT_EQ(frameAt(next - Duration::fromFlicks(1), kNtsc30).value, f);
    }
}

TEST(Frames, NearestRounding) {
    const auto half = frameStart(FrameIndex{10}, kFps30) + Duration::fromMilliseconds(10);  // < half a frame
    EXPECT_EQ(frameAt(half, kFps30, Rounding::NearestHalfAwayFromZero).value, 10);
    const auto later = frameStart(FrameIndex{10}, kFps30) + Duration::fromMilliseconds(20);  // > half a frame
    EXPECT_EQ(frameAt(later, kFps30, Rounding::NearestHalfAwayFromZero).value, 11);
    EXPECT_EQ(frameAt(later, kFps30).value, 10);
}

TEST(Samples, StartLookupAndLongDurations) {
    EXPECT_EQ(sampleStart(SampleIndex{48000}, 48000), Duration::fromSeconds(1));
    EXPECT_EQ(sampleAt(Duration::fromSeconds(1), 44100).value, 44100);
    // 4 hours of 48 kHz audio, exact.
    const std::int64_t n = 4LL * 3600 * 48000;
    EXPECT_EQ(sampleAt(sampleStart(SampleIndex{n}, 48000), 48000).value, n);
    EXPECT_THROW((void)sampleStart(SampleIndex{1}, 0), std::invalid_argument);
}
