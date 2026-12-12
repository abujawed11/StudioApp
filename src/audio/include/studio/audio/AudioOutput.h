#pragma once

// Audio output and the playback master clock.
//
// An AudioSink pulls interleaved float samples from the player on its own thread
// and reports how many frames have actually been played. During playback that
// count is the master clock: video follows audio, never the other way round.

#include "studio/core/Result.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace studio::audio {

class AudioSink {
public:
    // Fill `out` with up to `frames` frames (interleaved float, channels() per frame) and
    // return how many were written; the sink plays silence for the rest. Called on the
    // sink's thread: must not block for long.
    using Pull = std::function<std::size_t(float* out, std::size_t frames)>;

    virtual ~AudioSink() = default;

    [[nodiscard]] virtual int sampleRate() const noexcept = 0;
    [[nodiscard]] virtual int channels() const noexcept = 0;
    // A short description for logs and diagnostics.
    [[nodiscard]] virtual std::string description() const = 0;

    // Starts pulling and playing. The played-frame count restarts at 0.
    virtual core::Result<void> start(Pull pull) = 0;
    // Stops playing and stops calling `pull` before returning.
    virtual void stop() = 0;

    // Frames heard since start(), advancing smoothly between device updates. 0 when stopped.
    [[nodiscard]] virtual std::int64_t playedFrames() const = 0;
    // Set if the device disappeared (unplugged, disabled) while playing.
    [[nodiscard]] virtual bool deviceLost() const noexcept { return false; }
};

// The default Windows output device through WASAPI shared mode, at the device's mix rate and
// channel count (32-bit float). NotFound if the system has no output device.
[[nodiscard]] core::Result<std::unique_ptr<AudioSink>> openDefaultOutput();

// A sink without a device: consumes samples in real time and advances the clock with the
// system clock. Used for video without audio and when no output device is available.
[[nodiscard]] std::unique_ptr<AudioSink> makeSilentClock(int sampleRate = 48'000, int channels = 2);

}  // namespace studio::audio
