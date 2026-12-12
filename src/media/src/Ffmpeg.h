#pragma once

// Private to studio_media: FFmpeg includes, RAII owners and error mapping.
// FFmpeg objects are owned by these unique_ptr types from the moment they exist,
// so every early return releases them.

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libavutil/pixdesc.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include "studio/media/MediaInfo.h"

#include "studio/core/Cancellation.h"
#include "studio/core/Rational.h"
#include "studio/core/Result.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace studio::media::detail {

struct InputContextDeleter {
    void operator()(AVFormatContext* ctx) const noexcept { avformat_close_input(&ctx); }
};
using InputContextPtr = std::unique_ptr<AVFormatContext, InputContextDeleter>;

// Output muxer context; closes its file if still open.
struct OutputContextDeleter {
    void operator()(AVFormatContext* ctx) const noexcept {
        if (ctx->pb && ctx->oformat && !(ctx->oformat->flags & AVFMT_NOFILE)) {
            avio_closep(&ctx->pb);
        }
        avformat_free_context(ctx);
    }
};
using OutputContextPtr = std::unique_ptr<AVFormatContext, OutputContextDeleter>;

struct CodecContextDeleter {
    void operator()(AVCodecContext* ctx) const noexcept { avcodec_free_context(&ctx); }
};
using CodecContextPtr = std::unique_ptr<AVCodecContext, CodecContextDeleter>;

struct FrameDeleter {
    void operator()(AVFrame* f) const noexcept { av_frame_free(&f); }
};
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;

struct PacketDeleter {
    void operator()(AVPacket* p) const noexcept { av_packet_free(&p); }
};
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;

struct SwsDeleter {
    void operator()(SwsContext* c) const noexcept { sws_free_context(&c); }
};
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;

struct SwrDeleter {
    void operator()(SwrContext* c) const noexcept { swr_free(&c); }
};
using SwrPtr = std::unique_ptr<SwrContext, SwrDeleter>;

// `ticks` in `timeBase` as a Duration; nullopt for AV_NOPTS_VALUE, invalid time bases
// and values that overflow (damaged files).
[[nodiscard]] std::optional<core::Duration> durationOf(std::int64_t ticks, AVRational timeBase);

// Stream description shared by probeMedia and the readers.
[[nodiscard]] StreamInfo describeStream(const AVStream& s);

// av_strerror text for an AVERROR code.
[[nodiscard]] std::string errorText(int averror);

// Maps an AVERROR code to an ErrorCode with "<what>: <ffmpeg text>" as the message.
[[nodiscard]] core::Error makeError(int averror, std::string_view what);

// FFmpeg expects UTF-8 file names on Windows (it converts them to UTF-16 itself).
[[nodiscard]] std::string toUtf8(const std::filesystem::path& path);

// nullopt for 0/0 or other invalid rationals FFmpeg uses for "unknown".
[[nodiscard]] std::optional<core::Rational> toRational(AVRational r);

// AVIOInterruptCB adapter: `opaque` is a const CancellationToken*.
int interruptCallback(void* opaque) noexcept;
[[nodiscard]] AVIOInterruptCB makeInterrupt(const core::CancellationToken& token) noexcept;

}  // namespace studio::media::detail
