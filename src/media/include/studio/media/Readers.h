#pragma once

// Software decoding of one video or audio stream from a file.
//
// Times are SourceTime: offsets from the container's start (FFmpeg start_time),
// in flicks. A VideoReader and an AudioReader opened on the same file use the
// same origin, so their timestamps line up.
//
// Readers are not thread-safe: use one reader per thread. Every call that can
// block (open, next, frameAt, seek) honours the CancellationToken given to open().

#include "studio/media/MediaInfo.h"

#include "studio/core/Cancellation.h"
#include "studio/core/Result.h"
#include "studio/core/Time.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace studio::media {

// A decoded picture converted to 8-bit BGRA (premultiplied alpha is irrelevant: opaque).
struct VideoFrame {
    core::SourceTime time;   // presentation start
    core::Duration duration; // until the next frame
    int width = 0;
    int height = 0;
    int stride = 0;          // bytes per row (width * 4)
    bool keyFrame = false;
    std::vector<std::uint8_t> bgra;

    [[nodiscard]] core::SourceTime end() const { return time + duration; }
    [[nodiscard]] bool contains(core::SourceTime t) const { return time <= t && t < end(); }
};

struct VideoReaderOptions {
    int width = 0;   // output size; 0 = source size
    int height = 0;
    // frameAt() decodes forward instead of seeking when the target is at most this far
    // ahead of the current position (seeking costs a keyframe decode).
    core::Duration forwardDecodeLimit = core::Duration::fromSeconds(2);
};

class VideoReader {
public:
    // Errors: NotFound (file missing or no video stream), Unsupported, IoError, Cancelled.
    static core::Result<std::unique_ptr<VideoReader>> open(const std::filesystem::path& path,
                                                           const VideoReaderOptions& options = {},
                                                           const core::CancellationToken& cancel = {});
    ~VideoReader();
    VideoReader(const VideoReader&) = delete;
    VideoReader& operator=(const VideoReader&) = delete;

    [[nodiscard]] const StreamInfo& stream() const noexcept;
    [[nodiscard]] int outputWidth() const noexcept;
    [[nodiscard]] int outputHeight() const noexcept;

    // Next frame in presentation order; nullopt at the end of the stream.
    core::Result<std::optional<VideoFrame>> next();

    // The frame displayed at `t`: the one whose [time, end) contains t, or the first
    // frame if t is before it. NotFound if t is past the last frame.
    core::Result<VideoFrame> frameAt(core::SourceTime t);

    // Diagnostics: how many container seeks frameAt() has issued.
    [[nodiscard]] int seekCount() const noexcept;

private:
    struct Impl;
    explicit VideoReader(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

// Interleaved 32-bit float samples, in the reader's output format.
struct AudioBlock {
    core::SourceTime time;  // time of the first sample
    int sampleRate = 0;
    int channels = 0;
    std::vector<float> samples;

    [[nodiscard]] std::int64_t frameCount() const noexcept {
        return channels > 0 ? static_cast<std::int64_t>(samples.size()) / channels : 0;
    }
};

struct AudioReaderOptions {
    int sampleRate = 48'000;
    int channels = 2;  // the source is down/up-mixed to this
};

class AudioReader {
public:
    // Errors: NotFound (file missing or no audio stream), Unsupported, IoError, Cancelled.
    static core::Result<std::unique_ptr<AudioReader>> open(const std::filesystem::path& path,
                                                           const AudioReaderOptions& options = {},
                                                           const core::CancellationToken& cancel = {});
    ~AudioReader();
    AudioReader(const AudioReader&) = delete;
    AudioReader& operator=(const AudioReader&) = delete;

    [[nodiscard]] const StreamInfo& stream() const noexcept;
    [[nodiscard]] int sampleRate() const noexcept;
    [[nodiscard]] int channels() const noexcept;

    // Next block of samples; nullopt at the end of the stream.
    core::Result<std::optional<AudioBlock>> next();

    // After seek(t), the next block starts exactly at the first sample at or after t.
    core::Result<void> seek(core::SourceTime t);

private:
    struct Impl;
    explicit AudioReader(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace studio::media
