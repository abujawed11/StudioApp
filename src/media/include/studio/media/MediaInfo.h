#pragma once

// Media probing: what is inside a file (container, streams, codecs, timing).
// Backed by the FFmpeg libraries; no FFmpeg types appear in this header.

#include "studio/core/Cancellation.h"
#include "studio/core/Rational.h"
#include "studio/core/Result.h"
#include "studio/core/Time.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace studio::media {

enum class StreamKind { Video, Audio, Subtitle, Data, Attachment, Unknown };

struct StreamInfo {
    int index = -1;  // stream index inside the container
    StreamKind kind = StreamKind::Unknown;
    std::string codecName;                  // FFmpeg short name, e.g. "h264", "aac"
    core::Rational timeBase{1, 1};          // seconds per tick of this stream's timestamps
    std::optional<core::Duration> start;    // first timestamp, if the container states it
    std::optional<core::Duration> duration; // if the container states it
    std::int64_t bitRate = 0;               // bits/s, 0 if unknown
    std::int64_t frameCount = 0;            // 0 if unknown

    // Video
    int width = 0;
    int height = 0;
    std::string pixelFormat;                 // e.g. "yuv420p"; empty if unknown
    std::optional<core::FrameRate> frameRate;
    bool attachedPicture = false;            // cover art, not a real video track

    // Audio
    int sampleRate = 0;
    int channels = 0;
    std::string sampleFormat;                // e.g. "fltp"; empty if unknown
};

struct MediaInfo {
    std::string formatName;      // FFmpeg demuxer name(s), e.g. "mov,mp4,m4a,3gp,3g2,mj2"
    std::string formatLongName;
    std::optional<core::Duration> duration;
    std::int64_t bitRate = 0;
    std::vector<StreamInfo> streams;

    // First real video stream (cover art excluded) / first audio stream, or nullptr.
    [[nodiscard]] const StreamInfo* firstVideo() const noexcept;
    [[nodiscard]] const StreamInfo* firstAudio() const noexcept;
};

// Opens `path`, reads enough to describe its streams, and closes it.
// Errors: NotFound (missing file), Unsupported (not a recognised media file),
// IoError, Cancelled (token fired), InvalidArgument (empty path).
// Blocking; call from a worker thread for anything user-facing.
[[nodiscard]] core::Result<MediaInfo> probeMedia(const std::filesystem::path& path,
                                                 const core::CancellationToken& cancel = {});

[[nodiscard]] const char* toString(StreamKind kind) noexcept;

}  // namespace studio::media
