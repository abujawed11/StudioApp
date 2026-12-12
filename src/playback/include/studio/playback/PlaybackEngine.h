#pragma once

// Plays one media file: audio through an AudioSink (the master clock) and video
// frames decoded ahead into a small bounded queue. The UI polls position() and
// frameForPosition() from a timer; nothing here touches Qt.
//
// Threads while playing: the sink's thread (pulls audio from a lock-free ring),
// an audio decode thread (fills the ring) and a video decode thread (fills the
// frame queue). Both buffers are bounded, so memory does not grow with length.

#include "studio/audio/AudioOutput.h"
#include "studio/audio/SampleRing.h"
#include "studio/media/MediaInfo.h"
#include "studio/media/Readers.h"

#include "studio/core/Result.h"
#include "studio/core/Time.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace studio::playback {

struct PlaybackStats {
    std::int64_t framesShown = 0;
    std::int64_t framesDropped = 0;        // decoded but late: skipped to stay in sync
    std::int64_t audioUnderrunFrames = 0;  // silence played because audio decoding fell behind
    std::size_t maxQueuedFrames = 0;
};

class PlaybackEngine {
public:
    static constexpr std::size_t kVideoQueueCapacity = 6;  // decoded frames waiting to be shown
    static constexpr int kAudioRingMilliseconds = 1000;
    static constexpr int kAudioPrefillMilliseconds = 250;

    // Either reader may be null (audio-only or video-only), not both. The audio reader must
    // produce the sink's sample rate and channel count. `length` bounds playback.
    PlaybackEngine(std::unique_ptr<media::VideoReader> video, std::unique_ptr<media::AudioReader> audio,
                   std::unique_ptr<audio::AudioSink> sink, core::Duration length);
    ~PlaybackEngine();
    PlaybackEngine(const PlaybackEngine&) = delete;
    PlaybackEngine& operator=(const PlaybackEngine&) = delete;

    // Starts playing from `from` (clamped into the media). Blocks briefly until the first
    // video frame and some audio are decoded, so sound and picture start together.
    core::Result<void> play(core::SourceTime from);
    void pause();
    [[nodiscard]] bool isPlaying() const noexcept { return playing_; }

    // Master clock: the start position plus the audio the sink has played. Frozen while paused.
    [[nodiscard]] core::SourceTime position() const;
    // True once the clock reaches the end of the media.
    [[nodiscard]] bool finished() const;
    [[nodiscard]] core::Duration length() const noexcept { return length_; }

    // The frame due at position(), if it is newer than the last one returned. Frames whose
    // time has already passed are skipped and counted as dropped.
    std::optional<media::VideoFrame> frameForPosition();

    [[nodiscard]] PlaybackStats stats() const;
    // A decode or device error that stopped a stream, if any.
    [[nodiscard]] std::optional<core::Error> error() const;
    [[nodiscard]] bool hasVideo() const noexcept { return video_ != nullptr; }
    [[nodiscard]] bool hasAudio() const noexcept { return audio_ != nullptr; }
    [[nodiscard]] const audio::AudioSink& sink() const noexcept { return *sink_; }

private:
    void stopWorkers();
    void videoLoop(core::SourceTime from);
    void audioLoop();
    std::size_t pull(float* out, std::size_t frames);
    bool decodeAudioInto(std::vector<float>& carry);
    void setError(core::Error e);

    std::unique_ptr<media::VideoReader> video_;
    std::unique_ptr<media::AudioReader> audio_;
    std::unique_ptr<audio::AudioSink> sink_;
    core::Duration length_;
    audio::SampleRing ring_;

    std::atomic<bool> playing_{false};
    std::atomic<bool> stopWorkers_{false};
    core::SourceTime start_;
    core::SourceTime pausedAt_;

    // Video queue.
    mutable std::mutex videoMutex_;
    std::condition_variable videoCv_;
    std::deque<media::VideoFrame> queue_;
    bool videoEnded_ = false;
    std::optional<core::SourceTime> lastShown_;
    std::thread videoThread_;

    // Audio decode.
    std::mutex audioMutex_;
    std::condition_variable audioCv_;
    std::atomic<bool> audioEnded_{false};
    std::vector<float> carry_;  // decoded samples that did not fit in the ring yet
    std::thread audioThread_;

    mutable std::mutex statsMutex_;
    PlaybackStats stats_;
    std::optional<core::Error> error_;
    std::atomic<std::int64_t> underrun_{0};
};

struct OpenedPlayback {
    std::unique_ptr<PlaybackEngine> engine;
    std::string audioNote;  // set when the file has audio but it will not be heard (no device)
};

// Opens readers for `path` and an output: the default audio device when the file has
// audio (falling back to a silent clock if no device works), else a silent clock.
[[nodiscard]] core::Result<OpenedPlayback> openPlayback(const std::filesystem::path& path, const media::MediaInfo& info);

}  // namespace studio::playback
