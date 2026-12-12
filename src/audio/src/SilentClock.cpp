#include "studio/audio/AudioOutput.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace studio::audio {

namespace {

class SilentClock final : public AudioSink {
public:
    SilentClock(int rate, int channels) : rate_(rate), channels_(channels) {}
    ~SilentClock() override { stop(); }

    int sampleRate() const noexcept override { return rate_; }
    int channels() const noexcept override { return channels_; }
    std::string description() const override {
        return "silent clock (" + std::to_string(rate_) + " Hz, " + std::to_string(channels_) + " ch)";
    }

    core::Result<void> start(Pull pull) override {
        stop();
        pull_ = std::move(pull);
        start_ = Clock::now();
        running_ = true;
        quit_ = false;
        thread_ = std::thread([this] { run(); });
        return {};
    }

    void stop() override {
        {
            std::lock_guard lock(mutex_);
            quit_ = true;
        }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
        running_ = false;
    }

    std::int64_t playedFrames() const override {
        if (!running_) return 0;
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start_).count();
        return elapsed * rate_ / 1'000'000'000;
    }

private:
    using Clock = std::chrono::steady_clock;

    void run() {
        std::vector<float> scratch;
        std::int64_t pulled = 0;
        std::unique_lock lock(mutex_);
        while (!quit_) {
            wake_.wait_for(lock, std::chrono::milliseconds(5), [this] { return quit_; });
            if (quit_) break;
            const std::int64_t due = playedFrames() - pulled;
            if (due <= 0) continue;
            scratch.resize(static_cast<std::size_t>(due) * static_cast<std::size_t>(channels_));
            lock.unlock();
            if (pull_) pull_(scratch.data(), static_cast<std::size_t>(due));  // consumed and discarded
            lock.lock();
            pulled += due;
        }
    }

    const int rate_;
    const int channels_;
    Pull pull_;
    Clock::time_point start_;
    std::atomic<bool> running_{false};
    std::mutex mutex_;
    std::condition_variable wake_;
    bool quit_ = false;
    std::thread thread_;
};

}  // namespace

std::unique_ptr<AudioSink> makeSilentClock(int sampleRate, int channels) {
    return std::make_unique<SilentClock>(sampleRate, channels);
}

}  // namespace studio::audio
