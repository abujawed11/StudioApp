#include "studio/audio/AudioOutput.h"
#include "studio/audio/SampleRing.h"
#include "studio/media/MediaInfo.h"
#include "studio/media/Readers.h"
#include "studio/media/TestPattern.h"
#include "studio/playback/PlaybackEngine.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace studio;
using core::Duration;
using core::FrameIndex;
using core::FrameRate;
using core::SourceTime;
using std::chrono::milliseconds;

namespace {

SourceTime at(FrameIndex i, FrameRate rate) { return SourceTime::fromOffset(core::frameStart(i, rate)); }

// A sink whose clock the test drives: advance(n) pulls n frames and counts them as played.
class FakeSink final : public audio::AudioSink {
public:
    explicit FakeSink(int rate = 48'000, int channels = 2) : rate_(rate), channels_(channels) {}
    int sampleRate() const noexcept override { return rate_; }
    int channels() const noexcept override { return channels_; }
    std::string description() const override { return "fake"; }
    core::Result<void> start(Pull pull) override {
        std::lock_guard lock(m_);
        pull_ = std::move(pull);
        played_ = 0;
        return {};
    }
    void stop() override {
        std::lock_guard lock(m_);
        pull_ = nullptr;
        played_ = 0;
    }
    std::int64_t playedFrames() const override { return played_.load(); }

    // Returns the samples pulled (zeros where the player had nothing).
    std::vector<float> advance(std::size_t frames) {
        std::vector<float> out(frames * static_cast<std::size_t>(channels_), 0.0f);
        std::lock_guard lock(m_);
        if (pull_) pull_(out.data(), frames);
        played_ += static_cast<std::int64_t>(frames);
        return out;
    }

private:
    int rate_;
    int channels_;
    std::mutex m_;
    Pull pull_;
    std::atomic<std::int64_t> played_{0};
};

class PlaybackTest : public ::testing::Test {
protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir_ = fs::temp_directory_path() / ("studioapp_play_" + std::string(info->name()) + "_" + std::to_string(stamp));
        fs::create_directories(dir_);
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }
    fs::path fixture(const std::string& name, const media::TestPatternSpec& spec) {
        const fs::path path = dir_ / name;
        const auto r = media::writeTestPattern(path, spec);
        EXPECT_TRUE(r.ok()) << (r.ok() ? "" : r.error().message);
        return path;
    }
    // An engine on `path` with a FakeSink (returned through `sink`).
    std::unique_ptr<playback::PlaybackEngine> engine(const fs::path& path, Duration length, FakeSink*& sink,
                                                     bool withAudio = true, bool withVideo = true) {
        auto fake = std::make_unique<FakeSink>();
        sink = fake.get();
        std::unique_ptr<media::VideoReader> v;
        std::unique_ptr<media::AudioReader> a;
        if (withVideo) v = std::move(media::VideoReader::open(path)).value();
        if (withAudio) a = std::move(media::AudioReader::open(path, {48'000, 2})).value();
        return std::make_unique<playback::PlaybackEngine>(std::move(v), std::move(a), std::move(fake), length);
    }
    fs::path dir_;
};

}  // namespace

TEST(SampleRing, WrapsAroundAndReportsSpace) {
    audio::SampleRing ring(8);
    const float a[6] = {1, 2, 3, 4, 5, 6};
    EXPECT_EQ(ring.write(a, 6), 6u);
    float out[8] = {};
    EXPECT_EQ(ring.read(out, 4), 4u);
    EXPECT_EQ(ring.write(a, 6), 6u);  // wraps
    EXPECT_EQ(ring.write(a, 6), 0u);  // full
    EXPECT_EQ(ring.space(), 0u);
    EXPECT_EQ(ring.read(out, 8), 8u);
    const float expected[8] = {5, 6, 1, 2, 3, 4, 5, 6};
    for (int i = 0; i < 8; ++i) EXPECT_EQ(out[i], expected[i]) << i;
    EXPECT_EQ(ring.read(out, 1), 0u);
}

TEST(SampleRing, ProducerAndConsumerThreadsKeepOrder) {
    audio::SampleRing ring(1000);
    constexpr int kTotal = 2'000'000;
    std::thread producer([&] {
        float next = 0;
        std::vector<float> chunk(97);
        while (next < kTotal) {
            const std::size_t n = std::min<std::size_t>(chunk.size(), static_cast<std::size_t>(kTotal - next));
            for (std::size_t i = 0; i < n; ++i) chunk[i] = next + static_cast<float>(i);
            std::size_t done = 0;
            while (done < n) done += ring.write(chunk.data() + done, n - done);
            next += static_cast<float>(n);
        }
    });
    std::vector<float> buf(61);
    float expect = 0;
    bool ordered = true;
    while (expect < kTotal) {
        const std::size_t n = ring.read(buf.data(), buf.size());
        for (std::size_t i = 0; i < n; ++i) ordered = ordered && buf[i] == expect++;
    }
    producer.join();
    EXPECT_TRUE(ordered);
}

TEST(AudioSink, SilentClockAdvancesInRealTimeAndPulls) {
    auto sink = audio::makeSilentClock(48'000, 2);
    std::atomic<std::int64_t> pulled{0};
    ASSERT_TRUE(sink->start([&](float*, std::size_t n) {
        pulled += static_cast<std::int64_t>(n);
        return n;
    }).ok());
    const auto t0 = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(milliseconds(300));
    const auto played = sink->playedFrames();
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    sink->stop();
    EXPECT_NEAR(static_cast<double>(played) / 48'000.0, wall, 0.03);
    EXPECT_GT(pulled.load(), 48'000 / 5);
    EXPECT_EQ(sink->playedFrames(), 0);
}

// Real device. Plays silence for 0.5 s; skipped when the machine has no output device.
TEST(AudioSink, WasapiClockFollowsWallClock) {
    auto opened = audio::openDefaultOutput();
    if (!opened) GTEST_SKIP() << "no audio output: " << opened.error().message;
    auto& sink = *opened.value();
    std::cout << "[audio] " << sink.description() << "\n";
    std::atomic<std::int64_t> pulled{0};
    ASSERT_TRUE(sink.start([&](float* out, std::size_t n) {
        std::fill_n(out, n * static_cast<std::size_t>(sink.channels()), 0.0f);
        pulled += static_cast<std::int64_t>(n);
        return n;
    }).ok());
    const auto t0 = std::chrono::steady_clock::now();
    std::int64_t last = 0;
    bool monotonic = true;
    while (std::chrono::steady_clock::now() - t0 < milliseconds(500)) {
        const auto p = sink.playedFrames();
        monotonic = monotonic && p >= last;
        last = p;
        std::this_thread::sleep_for(milliseconds(2));
    }
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const double clock = static_cast<double>(sink.playedFrames()) / sink.sampleRate();
    sink.stop();
    std::cout << "[audio] after " << wall << " s wall: clock " << clock << " s, pulled "
              << static_cast<double>(pulled.load()) / sink.sampleRate() << " s\n";
    EXPECT_TRUE(monotonic);
    EXPECT_FALSE(sink.deviceLost());
    // The device starts after a short latency; afterwards it runs at the wall-clock rate.
    EXPECT_GT(clock, wall - 0.12);
    EXPECT_LT(clock, wall + 0.01);
    // Starting again restarts the count.
    ASSERT_TRUE(sink.start([](float*, std::size_t) { return std::size_t{0}; }).ok());
    EXPECT_LT(sink.playedFrames(), sink.sampleRate() / 10);
    sink.stop();
}

TEST_F(PlaybackTest, ShowsTheFrameDueAtTheAudioClock) {
    media::TestPatternSpec spec;
    spec.duration = Duration::fromSeconds(2);
    const auto path = fixture("av.mp4", spec);
    FakeSink* sink = nullptr;
    auto e = engine(path, spec.duration, sink);

    ASSERT_TRUE(e->play(SourceTime::origin()).ok());
    EXPECT_TRUE(e->isPlaying());
    // The first frame is available before the clock moves.
    auto f = e->frameForPosition();
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(f->time, SourceTime::origin());
    EXPECT_FALSE(e->frameForPosition().has_value());  // nothing newer yet

    // Advance the audio clock in 1/120 s steps (two ticks per frame); every frame is shown once.
    int shown = 1;
    for (int step = 1; step < 240; ++step) {
        sink->advance(400);
        std::this_thread::sleep_for(milliseconds(1));  // let the decoder keep up
        const SourceTime now = e->position();
        EXPECT_EQ(now, SourceTime::fromOffset(core::sampleStart(core::SampleIndex{400LL * step}, 48'000)));
        if (auto frame = e->frameForPosition()) {
            ++shown;
            // The newest frame that has started: within one frame of the clock, never ahead.
            EXPECT_LE(frame->time, now);
            EXPECT_GT(frame->end(), now) << "step " << step;
        }
    }
    const auto stats = e->stats();
    std::cout << "[play] shown " << stats.framesShown << ", dropped " << stats.framesDropped << ", max queued "
              << stats.maxQueuedFrames << ", underrun frames " << stats.audioUnderrunFrames << "\n";
    EXPECT_EQ(shown, 60);
    EXPECT_EQ(stats.framesDropped, 0);
    EXPECT_LE(stats.maxQueuedFrames, playback::PlaybackEngine::kVideoQueueCapacity);
    EXPECT_EQ(stats.audioUnderrunFrames, 0);
    EXPECT_FALSE(e->error().has_value());
}

TEST_F(PlaybackTest, LateFramesAreDroppedNotQueued) {
    media::TestPatternSpec spec;
    spec.duration = Duration::fromSeconds(2);
    const auto path = fixture("drop.mp4", spec);
    FakeSink* sink = nullptr;
    auto e = engine(path, spec.duration, sink);
    ASSERT_TRUE(e->play(SourceTime::origin()).ok());
    ASSERT_TRUE(e->frameForPosition().has_value());
    // Jump the clock by 4 frames at a time (a UI that only refreshes at 7.5 Hz).
    for (int i = 1; i <= 10; ++i) {
        for (int k = 0; k < 8; ++k) sink->advance(800);  // 4 frames of audio, pulled in small pieces
        std::this_thread::sleep_for(milliseconds(20));
        auto f = e->frameForPosition();
        ASSERT_TRUE(f.has_value()) << i;
        EXPECT_EQ(f->time, at(FrameIndex{4 * i}, spec.frameRate)) << i;
    }
    const auto stats = e->stats();
    EXPECT_EQ(stats.framesShown, 11);
    EXPECT_EQ(stats.framesDropped, 30);  // 3 skipped per jump
    EXPECT_LE(stats.maxQueuedFrames, playback::PlaybackEngine::kVideoQueueCapacity);
}

TEST_F(PlaybackTest, AudioMatchesTheDecodedSourceFromTheStartPoint) {
    media::TestPatternSpec spec;
    spec.duration = Duration::fromSeconds(2);
    const auto path = fixture("audio.mp4", spec);
    const SourceTime from = at(FrameIndex{21}, spec.frameRate);  // 0.7 s

    // Reference: what the reader produces from the same point.
    auto ref = std::move(media::AudioReader::open(path, {48'000, 2})).value();
    ASSERT_TRUE(ref->seek(from).ok());
    std::vector<float> expected;
    while (expected.size() < 48'000 * 2) {
        auto b = ref->next();
        ASSERT_TRUE(b.ok());
        if (!b.value()) break;
        expected.insert(expected.end(), b.value()->samples.begin(), b.value()->samples.end());
    }
    expected.resize(std::min<std::size_t>(expected.size(), 48'000));  // first 0.5 s, stereo

    FakeSink* sink = nullptr;
    auto e = engine(path, spec.duration, sink);
    ASSERT_TRUE(e->play(from).ok());
    std::vector<float> got;
    while (got.size() < expected.size()) {
        auto chunk = sink->advance(480);
        got.insert(got.end(), chunk.begin(), chunk.end());
        std::this_thread::sleep_for(milliseconds(1));
    }
    got.resize(expected.size());
    double maxDiff = 0;
    for (std::size_t i = 0; i < got.size(); ++i) maxDiff = std::max(maxDiff, std::abs(double(got[i]) - double(expected[i])));
    EXPECT_EQ(maxDiff, 0.0);
    EXPECT_EQ(e->stats().audioUnderrunFrames, 0);
    EXPECT_EQ(e->position(), from + core::sampleStart(core::SampleIndex{static_cast<std::int64_t>(got.size() / 2)}, 48'000));
}

TEST_F(PlaybackTest, PauseFreezesTheClockAndPlayResumes) {
    media::TestPatternSpec spec;
    spec.duration = Duration::fromSeconds(2);
    const auto path = fixture("pause.mp4", spec);
    FakeSink* sink = nullptr;
    auto e = engine(path, spec.duration, sink);
    ASSERT_TRUE(e->play(SourceTime::origin()).ok());
    sink->advance(24'000);  // 0.5 s
    e->pause();
    EXPECT_FALSE(e->isPlaying());
    const SourceTime paused = e->position();
    EXPECT_EQ(paused, SourceTime::fromOffset(Duration::fromMilliseconds(500)));
    sink->advance(24'000);  // the device is stopped: no effect
    EXPECT_EQ(e->position(), paused);

    ASSERT_TRUE(e->play(paused).ok());
    auto f = e->frameForPosition();
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(f->time, at(FrameIndex{15}, spec.frameRate));
    // Restarting many times does not leak threads or block.
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(e->play(at(FrameIndex{(i * 7) % 60}, spec.frameRate)).ok());
        sink->advance(1600);
        e->pause();
    }
}

TEST_F(PlaybackTest, StopsAtTheEndAndRejectsStartPastIt) {
    media::TestPatternSpec spec;
    spec.duration = Duration::fromSeconds(1);
    const auto path = fixture("end.mp4", spec);
    FakeSink* sink = nullptr;
    auto e = engine(path, spec.duration, sink);
    EXPECT_FALSE(e->play(SourceTime::fromOffset(spec.duration)).ok());
    ASSERT_TRUE(e->play(at(FrameIndex{25}, spec.frameRate)).ok());
    EXPECT_FALSE(e->finished());
    for (int i = 0; i < 20; ++i) {
        sink->advance(4800);
        std::this_thread::sleep_for(milliseconds(10));  // the decoder keeps up even on a loaded machine
        e->frameForPosition();
    }
    EXPECT_TRUE(e->finished());
    EXPECT_EQ(e->position(), SourceTime::fromOffset(spec.duration));  // clamped
    EXPECT_EQ(e->stats().framesShown + e->stats().framesDropped, 5);  // frames 25..29
}

TEST_F(PlaybackTest, VideoOnlyAndAudioOnlyFiles) {
    media::TestPatternSpec videoOnly;
    videoOnly.audio = false;
    const auto vpath = fixture("v.mp4", videoOnly);
    FakeSink* sink = nullptr;
    auto e = engine(vpath, videoOnly.duration, sink, /*withAudio=*/false);
    ASSERT_TRUE(e->play(SourceTime::origin()).ok());
    std::optional<media::VideoFrame> f = e->frameForPosition();
    for (int i = 0; i < 10; ++i) {  // 1/3 s in frame-sized steps, as the UI timer does
        sink->advance(1600);
        std::this_thread::sleep_for(milliseconds(5));
        if (auto next = e->frameForPosition()) f = std::move(next);
    }
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(f->time, at(FrameIndex{10}, videoOnly.frameRate));

    media::TestPatternSpec audioOnly;
    audioOnly.video = false;
    const auto apath = dir_ / "a.m4a";
    ASSERT_TRUE(media::writeTestPattern(apath, audioOnly).ok());
    auto a = engine(apath, audioOnly.duration, sink, /*withAudio=*/true, /*withVideo=*/false);
    ASSERT_TRUE(a->play(SourceTime::origin()).ok());
    const auto samples = sink->advance(4800);
    EXPECT_FALSE(a->frameForPosition().has_value());
    EXPECT_GT(*std::max_element(samples.begin(), samples.end()), 0.1f);  // the tone is audible
}

// End to end with real time: openPlayback picks the default device (or the silent clock),
// and over 2 s the clock tracks the wall clock and the shown frames keep up.
TEST_F(PlaybackTest, RealTimePlaybackKeepsSync) {
    media::TestPatternSpec spec;
    spec.duration = Duration::fromSeconds(2);
    spec.toneHz = 0;  // silence: the test may run on a machine with speakers on
    const auto path = fixture("rt.mp4", spec);
    auto info = media::probeMedia(path);
    ASSERT_TRUE(info.ok());
    auto opened = playback::openPlayback(path, info.value());
    ASSERT_TRUE(opened.ok()) << opened.error().message;
    auto& e = *opened.value().engine;
    std::cout << "[play] output: " << e.sink().description() << " " << opened.value().audioNote << "\n";

    ASSERT_TRUE(e.play(SourceTime::origin()).ok());
    const auto t0 = std::chrono::steady_clock::now();
    double worstLag = 0;
    while (!e.finished() && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(4)) {
        if (auto f = e.frameForPosition()) {
            // How far behind the clock the shown frame starts (one frame = 33 ms is normal).
            worstLag = std::max(worstLag, (e.position() - f->time).toSecondsApprox());
        }
        std::this_thread::sleep_for(milliseconds(8));  // ~120 Hz UI timer
    }
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const auto stats = e.stats();
    std::cout << "[play] 2 s took " << wall << " s; shown " << stats.framesShown << ", dropped " << stats.framesDropped
              << ", worst lag " << worstLag * 1000 << " ms, underrun " << stats.audioUnderrunFrames << " frames\n";
    EXPECT_TRUE(e.finished());
    EXPECT_NEAR(wall, 2.0, 0.25);
    EXPECT_GE(stats.framesShown, 55);
    EXPECT_LE(worstLag, 0.050);
    EXPECT_FALSE(e.error().has_value());
}
