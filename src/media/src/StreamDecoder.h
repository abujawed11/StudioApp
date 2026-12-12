#pragma once

// Private: one demuxer + one decoder for the best stream of a given type.
// Each reader owns its own StreamDecoder (its own file handle), so video and
// audio can seek independently without sharing packet queues.

#include "Ffmpeg.h"

#include <filesystem>
#include <memory>

namespace studio::media::detail {

class StreamDecoder {
public:
    // Errors: NotFound (file or stream type missing), Unsupported (no decoder), IoError, Cancelled.
    static core::Result<std::unique_ptr<StreamDecoder>> open(const std::filesystem::path& path, AVMediaType type,
                                                             const core::CancellationToken& cancel);

    StreamDecoder(const StreamDecoder&) = delete;
    StreamDecoder& operator=(const StreamDecoder&) = delete;

    // Decodes the next frame in presentation order into `out` (unreferenced first).
    // true = a frame, false = end of stream.
    core::Result<bool> receive(AVFrame* out);

    // Seeks so that decoding restarts at the last keyframe at or before `target`
    // (source time, origin = container start). Flushes the decoder.
    core::Result<void> seek(core::Duration target);

    // Presentation time of a frame relative to the container start, or nullopt if unknown.
    [[nodiscard]] std::optional<core::Duration> timeOf(const AVFrame& frame) const;

    [[nodiscard]] const AVStream& stream() const noexcept { return *fmt_->streams[index_]; }
    [[nodiscard]] const AVCodecContext& codec() const noexcept { return *dec_; }
    [[nodiscard]] const AVFormatContext& format() const noexcept { return *fmt_; }
    [[nodiscard]] const core::CancellationToken& cancel() const noexcept { return cancel_; }
    [[nodiscard]] int corruptPacketsSkipped() const noexcept { return corruptPackets_; }

private:
    StreamDecoder() = default;

    core::Result<void> sendNextPacket();

    core::CancellationToken cancel_;  // address handed to FFmpeg's interrupt callback
    InputContextPtr fmt_;
    CodecContextPtr dec_;
    PacketPtr pkt_;
    int index_ = -1;
    core::Duration origin_;           // container start_time
    bool demuxEnded_ = false;
    int corruptPackets_ = 0;
};

}  // namespace studio::media::detail
