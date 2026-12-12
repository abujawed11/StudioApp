#include "studio/core/Timecode.h"

#include <gtest/gtest.h>

using namespace studio::core;

TEST(Timecode, WholeAndFractionalRates) {
    const FrameRate fps30{30, 1};
    EXPECT_EQ(formatTimecode(Duration{}, fps30), "00:00:00;00");
    EXPECT_EQ(formatTimecode(frameStart(FrameIndex{29}, fps30), fps30), "00:00:00;29");
    EXPECT_EQ(formatTimecode(frameStart(FrameIndex{30}, fps30), fps30), "00:00:01;00");
    EXPECT_EQ(formatTimecode(Duration::fromSeconds(3661), fps30), "01:01:01;00");
    EXPECT_EQ(formatTimecode(Duration::fromSeconds(3661), fps30, false), "01:01:01");

    // 29.97: 30000 frames = 1001 s exactly. The displayed clock stays on wall time.
    const FrameRate ntsc{30000, 1001};
    EXPECT_EQ(formatTimecode(frameStart(FrameIndex{30000}, ntsc), ntsc), "00:16:41;00");
}

TEST(Timecode, NegativeAndHighFrameRates) {
    const FrameRate fps30{30, 1};
    EXPECT_EQ(formatTimecode(-Duration::fromSeconds(2), fps30), "-00:00:02;00");
    const FrameRate fps120{120, 1};
    EXPECT_EQ(formatTimecode(frameStart(FrameIndex{119}, fps120), fps120), "00:00:00;119");
}

TEST(Timecode, LongDurations) {
    const FrameRate fps30{30, 1};
    EXPECT_EQ(formatTimecode(Duration::fromSeconds(100 * 3600), fps30), "100:00:00;00");
}
