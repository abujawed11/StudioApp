#include "studio/media/FfmpegBuildInfo.h"
#include "studio/media/MediaInfo.h"
#include "studio/media/TestPattern.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
using namespace studio;
using core::Duration;
using core::ErrorCode;

namespace {

// A fresh temp folder per test, removed afterwards.
class MediaTest : public ::testing::Test {
protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir_ = fs::temp_directory_path() / ("studioapp_media_" + std::string(info->name()) + "_" + std::to_string(stamp));
        fs::create_directories(dir_);
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }
    [[nodiscard]] fs::path file(const fs::path& name) const { return dir_ / name; }

    fs::path dir_;
};

double seconds(Duration d) { return d.toSecondsApprox(); }

}  // namespace

// ADR-004: the linked FFmpeg must be the LGPL configuration we chose.
TEST(FfmpegBuild, IsLgplWithChosenFeatures) {
    const auto info = media::ffmpegBuildInfo();
    std::cout << "[ffmpeg] version " << info.version << ", avcodec " << info.avcodecVersion << ", avformat "
              << info.avformatVersion << ", avutil " << info.avutilVersion << "\n[ffmpeg] license: " << info.license
              << "\n[ffmpeg] configuration: " << info.configuration << "\n";

    EXPECT_TRUE(media::isLgplBuild(info)) << info.license;
    EXPECT_NE(info.license.find("LGPL"), std::string::npos);
    EXPECT_FALSE(media::isConfigured(info, "gpl"));
    EXPECT_FALSE(media::isConfigured(info, "nonfree"));
    EXPECT_FALSE(media::isConfigured(info, "version3"));
    for (const char* feature : {"d3d11va", "mediafoundation", "nvenc", "nvdec", "libvpl", "amf", "zlib"}) {
        EXPECT_TRUE(media::isConfigured(info, feature)) << "--enable-" << feature << " missing";
    }
    EXPECT_EQ(info.avcodecVersion.substr(0, 3), "63.");
}

TEST(FfmpegBuild, IsConfiguredMatchesWholeFlagsOnly) {
    media::FfmpegBuildInfo info;
    info.license = "LGPL version 2.1 or later";
    info.configuration = "--enable-gpl-ish --enable-amf --enable-nonfreeX";
    EXPECT_FALSE(media::isConfigured(info, "gpl"));
    EXPECT_FALSE(media::isConfigured(info, "nonfree"));
    EXPECT_TRUE(media::isConfigured(info, "amf"));
    EXPECT_TRUE(media::isLgplBuild(info));
    info.configuration += " --enable-gpl";
    EXPECT_FALSE(media::isLgplBuild(info));
}

TEST_F(MediaTest, WritesAndProbesMp4WithVideoAndAudio) {
    const fs::path path = file("pattern.mp4");
    media::TestPatternSpec spec;  // 320x180, 30 fps, 1 s, 48 kHz stereo
    const auto written = media::writeTestPattern(path, spec);
    ASSERT_TRUE(written.ok()) << written.error().message;
    ASSERT_TRUE(fs::exists(path));
    EXPECT_GT(fs::file_size(path), 1000u);

    const auto probed = media::probeMedia(path);
    ASSERT_TRUE(probed.ok()) << probed.error().message;
    const media::MediaInfo& info = probed.value();
    EXPECT_NE(info.formatName.find("mp4"), std::string::npos) << info.formatName;
    ASSERT_EQ(info.streams.size(), 2u);

    const auto* v = info.firstVideo();
    ASSERT_NE(v, nullptr);
    EXPECT_EQ(v->codecName, "mpeg4");
    EXPECT_EQ(v->width, 320);
    EXPECT_EQ(v->height, 180);
    EXPECT_EQ(v->pixelFormat, "yuv420p");
    ASSERT_TRUE(v->frameRate.has_value());
    EXPECT_EQ(*v->frameRate, core::FrameRate(30, 1));
    EXPECT_EQ(v->frameCount, 30);
    ASSERT_TRUE(v->duration.has_value());
    EXPECT_EQ(*v->duration, Duration::fromSeconds(1));  // 30 frames x 1/30 s, exact in flicks

    const auto* a = info.firstAudio();
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(a->codecName, "aac");
    EXPECT_EQ(a->sampleRate, 48000);
    EXPECT_EQ(a->channels, 2);
    EXPECT_EQ(a->sampleFormat, "fltp");

    ASSERT_TRUE(info.duration.has_value());
    // AAC priming/padding can lengthen the container by a few audio frames.
    EXPECT_NEAR(seconds(*info.duration), 1.0, 0.1);
}

TEST_F(MediaTest, WritesAndProbeMkvVideoOnlyAtNtscRate) {
    const fs::path path = file("ntsc.mkv");
    media::TestPatternSpec spec;
    spec.audio = false;
    spec.frameRate = core::FrameRate(30000, 1001);
    spec.duration = Duration::fromSeconds(2);
    const auto written = media::writeTestPattern(path, spec);
    ASSERT_TRUE(written.ok()) << written.error().message;

    const auto probed = media::probeMedia(path);
    ASSERT_TRUE(probed.ok()) << probed.error().message;
    const auto& info = probed.value();
    EXPECT_EQ(info.formatName.find("matroska"), 0u) << info.formatName;
    EXPECT_EQ(info.firstAudio(), nullptr);
    const auto* v = info.firstVideo();
    ASSERT_NE(v, nullptr);
    ASSERT_TRUE(v->frameRate.has_value());
    // Matroska stores millisecond timestamps, so the rate is measured, not stored exactly.
    EXPECT_NEAR(v->frameRate->approx(), 29.97, 0.01);
    ASSERT_TRUE(info.duration.has_value());
    EXPECT_NEAR(seconds(*info.duration), 2.0, 0.05);
}

TEST_F(MediaTest, HandlesNonAsciiPaths) {
    const fs::path folder = file(u8"हिन्दी फ़ोल्डर");
    fs::create_directories(folder);
    const fs::path path = folder / u8"टेस्ट क्लिप.mp4";
    media::TestPatternSpec spec;
    spec.duration = Duration::fromMilliseconds(500);
    const auto written = media::writeTestPattern(path, spec);
    ASSERT_TRUE(written.ok()) << written.error().message;
    ASSERT_TRUE(fs::exists(path));

    const auto probed = media::probeMedia(path);
    ASSERT_TRUE(probed.ok()) << probed.error().message;
    EXPECT_NE(probed.value().firstVideo(), nullptr);
    EXPECT_NE(probed.value().firstAudio(), nullptr);
}

TEST_F(MediaTest, MissingFileIsNotFound) {
    const auto probed = media::probeMedia(file("does_not_exist.mp4"));
    ASSERT_FALSE(probed.ok());
    EXPECT_EQ(probed.error().code, ErrorCode::NotFound) << probed.error().message;
}

TEST_F(MediaTest, NonMediaFileIsRejected) {
    const fs::path path = file("zeros.dat");
    {
        std::ofstream out(path, std::ios::binary);
        const std::string zeros(64 * 1024, '\0');
        out.write(zeros.data(), static_cast<std::streamsize>(zeros.size()));
    }
    const auto probed = media::probeMedia(path);
    ASSERT_FALSE(probed.ok());
    EXPECT_EQ(probed.error().code, ErrorCode::Unsupported) << probed.error().message;
}

TEST_F(MediaTest, EmptyPathIsInvalid) {
    const auto probed = media::probeMedia(fs::path());
    ASSERT_FALSE(probed.ok());
    EXPECT_EQ(probed.error().code, ErrorCode::InvalidArgument);
}

TEST_F(MediaTest, CancelledWorkStopsAndLeavesNoFile) {
    core::CancellationSource source;
    source.cancel();

    const fs::path path = file("cancelled.mp4");
    const auto written = media::writeTestPattern(path, {}, source.token());
    ASSERT_FALSE(written.ok());
    EXPECT_EQ(written.error().code, ErrorCode::Cancelled);
    EXPECT_FALSE(fs::exists(path));

    ASSERT_TRUE(media::writeTestPattern(path, {}).ok());
    const auto probed = media::probeMedia(path, source.token());
    ASSERT_FALSE(probed.ok());
    EXPECT_EQ(probed.error().code, ErrorCode::Cancelled);
}

TEST_F(MediaTest, RejectsInvalidSpecs) {
    media::TestPatternSpec odd;
    odd.width = 321;
    EXPECT_EQ(media::writeTestPattern(file("odd.mp4"), odd).error().code, ErrorCode::InvalidArgument);

    media::TestPatternSpec none;
    none.video = false;
    none.audio = false;
    EXPECT_EQ(media::writeTestPattern(file("none.mp4"), none).error().code, ErrorCode::InvalidArgument);

    const auto unknownExt = media::writeTestPattern(file("clip.unknownext"), {});
    ASSERT_FALSE(unknownExt.ok());
    EXPECT_FALSE(fs::exists(file("clip.unknownext")));
}

// Repeated open/close must not leak handles: the temp folder must be deletable
// afterwards (an open handle would block deletion on Windows).
TEST_F(MediaTest, RepeatedProbesReleaseFiles) {
    const fs::path path = file("repeat.mp4");
    ASSERT_TRUE(media::writeTestPattern(path, {}).ok());
    for (int i = 0; i < 50; ++i) {
        ASSERT_TRUE(media::probeMedia(path).ok());
    }
    std::error_code ec;
    fs::remove(path, ec);
    EXPECT_FALSE(ec) << ec.message();
}
