#include "studio/media/AsyncFrameReader.h"
#include "studio/media/FfmpegLog.h"
#include "studio/media/MediaInfo.h"
#include "studio/media/Readers.h"
#include "studio/media/TestPattern.h"

#include <gtest/gtest.h>

#include <windows.h>
#include <psapi.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace studio;
using core::Duration;
using core::ErrorCode;
using core::FrameIndex;
using core::FrameRate;
using core::SourceTime;

namespace {

class DecodeTest : public ::testing::Test {
protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir_ = fs::temp_directory_path() / ("studioapp_decode_" + std::string(info->name()) + "_" + std::to_string(stamp));
        fs::create_directories(dir_);
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }

    // Writes a fixture; the moving bar is at x = 8 * frameIndex, so frames up to
    // width/8 - 1 are distinguishable by content.
    fs::path fixture(const std::string& name, media::TestPatternSpec spec) {
        const fs::path path = dir_ / name;
        const auto r = media::writeTestPattern(path, spec);
        EXPECT_TRUE(r.ok()) << (r.ok() ? "" : r.error().message);
        return path;
    }

    fs::path dir_;
};

SourceTime at(FrameIndex i, FrameRate rate) { return SourceTime::fromOffset(core::frameStart(i, rate)); }

// Finds the 16-pixel bright bar drawn by writeTestPattern and returns the frame index it encodes.
std::int64_t barFrameIndex(const media::VideoFrame& f) {
    std::vector<long long> column(static_cast<std::size_t>(f.width), 0);
    for (int y = 0; y < f.height; ++y) {
        const std::uint8_t* row = f.bgra.data() + static_cast<std::size_t>(y) * f.stride;
        for (int x = 0; x < f.width; ++x) {
            column[static_cast<std::size_t>(x)] += row[x * 4] + row[x * 4 + 1] + row[x * 4 + 2];
        }
    }
    int best = 0;
    long long bestSum = -1;
    for (int x = 0; x + 16 <= f.width; ++x) {
        long long sum = 0;
        for (int k = 0; k < 16; ++k) sum += column[static_cast<std::size_t>(x + k)];
        if (sum > bestSum) {
            bestSum = sum;
            best = x;
        }
    }
    return (best + 4) / 8;  // nearest multiple of 8 (compression may blur the edge by a pixel)
}

std::int64_t zeroCrossings(const media::AudioBlock& all, int channel) {
    std::int64_t n = 0;
    for (std::int64_t i = 1; i < all.frameCount(); ++i) {
        const float a = all.samples[static_cast<std::size_t>((i - 1) * all.channels + channel)];
        const float b = all.samples[static_cast<std::size_t>(i * all.channels + channel)];
        if ((a < 0.0f) != (b < 0.0f)) ++n;
    }
    return n;
}

// Reads the whole stream into one block (time = first block's time).
media::AudioBlock readAll(media::AudioReader& r) {
    media::AudioBlock all;
    bool first = true;
    for (;;) {
        auto b = r.next();
        EXPECT_TRUE(b.ok()) << (b.ok() ? "" : b.error().message);
        if (!b.ok() || !b.value()) break;
        if (first) {
            all.time = b.value()->time;
            all.sampleRate = b.value()->sampleRate;
            all.channels = b.value()->channels;
            first = false;
        }
        all.samples.insert(all.samples.end(), b.value()->samples.begin(), b.value()->samples.end());
    }
    return all;
}

std::size_t privateBytes() {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc));
    return pmc.PrivateUsage;
}

}  // namespace

TEST_F(DecodeTest, SequentialVideoReturnsEveryFrameInOrder) {
    media::TestPatternSpec spec;  // 320x180, 30 fps, 1 s
    const auto path = fixture("seq.mp4", spec);
    auto reader = media::VideoReader::open(path);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    auto& r = *reader.value();
    EXPECT_EQ(r.outputWidth(), 320);
    EXPECT_EQ(r.outputHeight(), 180);

    std::int64_t i = 0;
    for (;; ++i) {
        auto f = r.next();
        ASSERT_TRUE(f.ok()) << f.error().message;
        if (!f.value()) break;
        const media::VideoFrame& frame = *f.value();
        EXPECT_EQ(frame.time, at(FrameIndex{i}, spec.frameRate)) << "frame " << i;
        EXPECT_EQ(frame.duration, core::frameStart(FrameIndex{1}, spec.frameRate));
        EXPECT_EQ(frame.stride, 320 * 4);
        ASSERT_EQ(frame.bgra.size(), 320u * 4u * 180u);
        EXPECT_EQ(barFrameIndex(frame), i) << "content of frame " << i;
        if (i == 0) EXPECT_TRUE(frame.keyFrame);
    }
    EXPECT_EQ(i, 30);
}

TEST_F(DecodeTest, FrameAtIsFrameAccurateInAnyOrder) {
    media::TestPatternSpec spec;
    spec.width = 768;  // bar positions for 96 distinct frames
    spec.height = 64;
    spec.audio = false;
    spec.duration = Duration::fromSeconds(3);  // 90 frames, keyframe every 30
    const auto path = fixture("seek.mp4", spec);
    auto reader = media::VideoReader::open(path);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    auto& r = *reader.value();

    const Duration halfFrame = Duration::fromFlicks(core::frameStart(FrameIndex{1}, spec.frameRate).flicks() / 2);
    std::vector<std::int64_t> targets = {0, 89, 45, 44, 31, 30, 29, 1, 60, 59, 88, 2, 75, 15};
    std::mt19937 rng(1234);
    for (int k = 0; k < 40; ++k) targets.push_back(static_cast<std::int64_t>(rng() % 90));

    for (const std::int64_t i : targets) {
        for (const Duration offset : {Duration{}, halfFrame}) {
            const SourceTime t = at(FrameIndex{i}, spec.frameRate) + offset;
            auto f = r.frameAt(t);
            ASSERT_TRUE(f.ok()) << "frame " << i << ": " << f.error().message;
            EXPECT_EQ(f.value().time, at(FrameIndex{i}, spec.frameRate)) << "frame " << i;
            EXPECT_TRUE(f.value().contains(t));
            EXPECT_EQ(barFrameIndex(f.value()), i) << "content at frame " << i;
        }
    }
}

TEST_F(DecodeTest, ForwardFrameStepsDoNotSeek) {
    media::TestPatternSpec spec;
    spec.audio = false;
    spec.duration = Duration::fromSeconds(2);
    const auto path = fixture("step.mp4", spec);
    auto reader = media::VideoReader::open(path);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    auto& r = *reader.value();
    for (std::int64_t i = 0; i < 60; ++i) {
        auto f = r.frameAt(at(FrameIndex{i}, spec.frameRate));
        ASSERT_TRUE(f.ok()) << f.error().message;
        EXPECT_EQ(f.value().time, at(FrameIndex{i}, spec.frameRate));
    }
    EXPECT_LE(r.seekCount(), 1);  // at most the initial positioning
}

TEST_F(DecodeTest, FrameAtPastTheEndIsNotFound) {
    media::TestPatternSpec spec;
    spec.audio = false;
    const auto path = fixture("end.mp4", spec);
    auto reader = media::VideoReader::open(path);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    auto last = reader.value()->frameAt(at(FrameIndex{29}, spec.frameRate));
    ASSERT_TRUE(last.ok()) << last.error().message;
    auto past = reader.value()->frameAt(SourceTime::fromOffset(Duration::fromSeconds(1)));
    ASSERT_FALSE(past.ok());
    EXPECT_EQ(past.error().code, ErrorCode::NotFound);
    // The reader recovers: seeking back still works.
    auto again = reader.value()->frameAt(at(FrameIndex{3}, spec.frameRate));
    ASSERT_TRUE(again.ok()) << again.error().message;
    EXPECT_EQ(barFrameIndex(again.value()), 3);
}

TEST_F(DecodeTest, ScalesToRequestedSize) {
    const auto path = fixture("scale.mp4", {});
    media::VideoReaderOptions opts;
    opts.width = 160;
    opts.height = 90;
    auto reader = media::VideoReader::open(path, opts);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    auto f = reader.value()->next();
    ASSERT_TRUE(f.ok() && f.value());
    EXPECT_EQ(f.value()->width, 160);
    EXPECT_EQ(f.value()->height, 90);
    EXPECT_EQ(f.value()->bgra.size(), 160u * 90u * 4u);
}

TEST_F(DecodeTest, AudioDecodesFullLengthWithCorrectTones) {
    const auto path = fixture("tone.mp4", {});  // 1 s, 48 kHz stereo, 440 Hz left, 880 Hz right
    auto reader = media::AudioReader::open(path);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    const auto all = readAll(*reader.value());
    EXPECT_EQ(all.sampleRate, 48000);
    ASSERT_EQ(all.channels, 2);
    EXPECT_EQ(all.time, SourceTime::origin());
    std::cout << "[decode] AAC round trip: " << all.frameCount() << " samples for 1 s at 48 kHz\n";
    EXPECT_NEAR(static_cast<double>(all.frameCount()), 48000.0, 1024.0);
    // A sine of f Hz crosses zero 2f times per second.
    const double seconds = static_cast<double>(all.frameCount()) / 48000.0;
    EXPECT_NEAR(zeroCrossings(all, 0) / seconds, 880.0, 880.0 * 0.03);
    EXPECT_NEAR(zeroCrossings(all, 1) / seconds, 1760.0, 1760.0 * 0.03);
}

TEST_F(DecodeTest, AudioResamplesAndDownmixes) {
    const auto path = fixture("tone.mp4", {});
    media::AudioReaderOptions opts;
    opts.sampleRate = 44100;
    opts.channels = 1;
    auto reader = media::AudioReader::open(path, opts);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    const auto all = readAll(*reader.value());
    EXPECT_EQ(all.sampleRate, 44100);
    EXPECT_EQ(all.channels, 1);
    EXPECT_NEAR(static_cast<double>(all.frameCount()), 44100.0, 1100.0);
}

TEST_F(DecodeTest, AudioSeekStartsExactlyAtTarget) {
    media::TestPatternSpec spec;
    spec.video = false;
    spec.duration = Duration::fromSeconds(2);
    const auto path = fixture("seek.m4a", spec);
    auto reader = media::AudioReader::open(path);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    auto& r = *reader.value();

    for (const std::int64_t ms : {1500, 250, 1000, 0, 1999}) {
        const SourceTime target = SourceTime::fromOffset(Duration::fromMilliseconds(ms));
        ASSERT_TRUE(r.seek(target).ok());
        auto b = r.next();
        ASSERT_TRUE(b.ok() && b.value()) << "seek to " << ms << " ms";
        EXPECT_EQ(b.value()->time, target) << "seek to " << ms << " ms";
        const auto rest = readAll(r);
        const double expected = (2000.0 - ms) / 1000.0 * 48000.0 - static_cast<double>(b.value()->frameCount());
        EXPECT_NEAR(static_cast<double>(rest.frameCount()), expected, 1024.0) << "seek to " << ms << " ms";
    }
}

TEST_F(DecodeTest, MissingStreamsAndFilesAreReported) {
    media::TestPatternSpec audioOnly;
    audioOnly.video = false;
    const auto path = fixture("audio_only.m4a", audioOnly);
    auto v = media::VideoReader::open(path);
    ASSERT_FALSE(v.ok());
    EXPECT_EQ(v.error().code, ErrorCode::NotFound) << v.error().message;

    auto missing = media::AudioReader::open(dir_ / "missing.mp4");
    ASSERT_FALSE(missing.ok());
    EXPECT_EQ(missing.error().code, ErrorCode::NotFound);

    core::CancellationSource cancelled;
    cancelled.cancel();
    auto c = media::VideoReader::open(fixture("c.mp4", {}), {}, cancelled.token());
    ASSERT_FALSE(c.ok());
    EXPECT_EQ(c.error().code, ErrorCode::Cancelled);
}

TEST_F(DecodeTest, CancellingStopsAnOpenReader) {
    core::CancellationSource source;
    auto reader = media::VideoReader::open(fixture("cancel.mp4", {}), {}, source.token());
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    ASSERT_TRUE(reader.value()->next().ok());
    source.cancel();
    auto f = reader.value()->frameAt(at(FrameIndex{20}, FrameRate(30, 1)));
    ASSERT_FALSE(f.ok());
    EXPECT_EQ(f.error().code, ErrorCode::Cancelled);
}

// Phase 2 exit criterion: resource usage stays bounded during repeated seeks.
TEST_F(DecodeTest, RepeatedSeeksKeepMemoryBounded) {
    media::TestPatternSpec spec;
    spec.width = 640;
    spec.height = 360;
    spec.duration = Duration::fromSeconds(3);
    const auto path = fixture("memory.mp4", spec);
    auto reader = media::VideoReader::open(path);
    ASSERT_TRUE(reader.ok()) << reader.error().message;
    auto audio = media::AudioReader::open(path);
    ASSERT_TRUE(audio.ok()) << audio.error().message;

    std::mt19937 rng(99);
    auto seekBurst = [&](int count) {
        for (int k = 0; k < count; ++k) {
            const std::int64_t i = static_cast<std::int64_t>(rng() % 90);
            auto f = reader.value()->frameAt(at(FrameIndex{i}, spec.frameRate));
            ASSERT_TRUE(f.ok()) << f.error().message;
            ASSERT_TRUE(audio.value()->seek(at(FrameIndex{i}, spec.frameRate)).ok());
            ASSERT_TRUE(audio.value()->next().ok());
        }
    };
    seekBurst(30);  // warm-up: decoder pools and caches reach steady state
    const std::size_t before = privateBytes();
    seekBurst(300);
    const std::size_t after = privateBytes();
    const double growthMiB = (static_cast<double>(after) - static_cast<double>(before)) / (1024.0 * 1024.0);
    std::cout << "[decode] private bytes before " << before / 1024 << " KiB, after " << after / 1024
              << " KiB, growth " << growthMiB << " MiB over 300 seeks (video " << reader.value()->seekCount()
              << " container seeks)\n";
    EXPECT_LT(growthMiB, 8.0);
}

TEST(FfmpegLogRouting, WarningsReachTheSink) {
    std::mutex m;
    std::vector<std::string> lines;
    media::setFfmpegLogVerbose(false);
    media::routeFfmpegLog([&](media::FfmpegLogLevel level, std::string_view line) {
        std::lock_guard lock(m);
        if (level <= media::FfmpegLogLevel::Warning) lines.emplace_back(line);
    });

    const fs::path path = fs::temp_directory_path() / "studioapp_log_zeros.dat";
    {
        std::ofstream out(path, std::ios::binary);
        const std::string zeros(64 * 1024, '\0');
        out.write(zeros.data(), static_cast<std::streamsize>(zeros.size()));
    }
    (void)media::probeMedia(path);  // FFmpeg warns about a low-score format guess
    media::routeFfmpegLog(nullptr);
    std::error_code ec;
    fs::remove(path, ec);

    std::lock_guard lock(m);
    ASSERT_FALSE(lines.empty());
    bool found = false;
    for (const auto& l : lines) {
        EXPECT_EQ(l.find('\n'), std::string::npos);
        found = found || l.find("score") != std::string::npos;
    }
    EXPECT_TRUE(found);
}

// Scrubbing: a burst of requests is coalesced (latest wins), the last request is
// always answered, and every answered frame matches its request.
TEST_F(DecodeTest, AsyncReaderAnswersLatestRequest) {
    media::TestPatternSpec spec;
    spec.width = 640;  // bar positions for 80 distinct frames
    spec.height = 64;
    spec.audio = false;
    spec.duration = Duration::fromSeconds(2);
    const auto path = fixture("async.mp4", spec);
    auto opened = media::VideoReader::open(path);
    ASSERT_TRUE(opened.ok()) << opened.error().message;

    std::mutex m;
    std::condition_variable cv;
    std::vector<std::pair<std::uint64_t, std::int64_t>> answered;  // request id -> bar frame index
    std::atomic<int> errors{0};
    std::vector<std::int64_t> requestedFrame(1, -1);  // index = request id

    media::AsyncFrameReader async(std::move(opened).value(), [&](std::uint64_t id, core::Result<media::VideoFrame> f) {
        if (!f.ok()) {
            ++errors;
            return;
        }
        const std::int64_t bar = barFrameIndex(f.value());
        std::lock_guard lock(m);
        answered.emplace_back(id, bar);
        cv.notify_all();
    });

    std::uint64_t last = 0;
    for (std::int64_t i = 0; i < 60; ++i) {
        const std::int64_t frame = (i * 7) % 60;
        {
            std::lock_guard lock(m);
            requestedFrame.push_back(frame);
        }
        last = async.request(at(FrameIndex{frame}, spec.frameRate));
        ASSERT_EQ(last, static_cast<std::uint64_t>(i + 1));
    }
    std::unique_lock lock(m);
    ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds(10), [&] { return !answered.empty() && answered.back().first == last; }));
    EXPECT_EQ(errors.load(), 0);
    for (const auto& [id, bar] : answered) {
        EXPECT_EQ(bar, requestedFrame[static_cast<std::size_t>(id)]) << "request " << id;
    }
    std::cout << "[decode] async: 60 requests, " << answered.size() << " decoded, " << async.droppedRequests()
              << " replaced before decoding\n";
    EXPECT_EQ(answered.size() + async.droppedRequests(), 60u);
}
