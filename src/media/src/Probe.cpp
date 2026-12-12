#include "studio/media/MediaInfo.h"

#include "Ffmpeg.h"

#include <exception>

namespace studio::media {

namespace {

using core::Error;
using core::ErrorCode;

// Timestamps from damaged files can be absurd; treat values that overflow as unknown.
std::optional<core::Duration> durationOf(std::int64_t ticks, AVRational timeBase) {
    if (ticks == AV_NOPTS_VALUE) {
        return std::nullopt;
    }
    const auto tb = detail::toRational(timeBase);
    if (!tb) {
        return std::nullopt;
    }
    try {
        return core::Duration::fromTicks(ticks, *tb);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

StreamKind kindOf(AVMediaType type) {
    switch (type) {
    case AVMEDIA_TYPE_VIDEO: return StreamKind::Video;
    case AVMEDIA_TYPE_AUDIO: return StreamKind::Audio;
    case AVMEDIA_TYPE_SUBTITLE: return StreamKind::Subtitle;
    case AVMEDIA_TYPE_DATA: return StreamKind::Data;
    case AVMEDIA_TYPE_ATTACHMENT: return StreamKind::Attachment;
    default: return StreamKind::Unknown;
    }
}

std::string nameOr(const char* s) { return s ? std::string(s) : std::string(); }

StreamInfo describe(const AVStream& s) {
    const AVCodecParameters& par = *s.codecpar;
    StreamInfo info;
    info.index = s.index;
    info.kind = kindOf(par.codec_type);
    info.codecName = nameOr(avcodec_get_name(par.codec_id));
    if (const auto tb = detail::toRational(s.time_base)) {
        info.timeBase = *tb;
    }
    info.start = durationOf(s.start_time, s.time_base);
    info.duration = durationOf(s.duration, s.time_base);
    info.bitRate = par.bit_rate;
    info.frameCount = s.nb_frames;

    if (info.kind == StreamKind::Video) {
        info.width = par.width;
        info.height = par.height;
        info.pixelFormat = nameOr(av_get_pix_fmt_name(static_cast<AVPixelFormat>(par.format)));
        info.attachedPicture = (s.disposition & AV_DISPOSITION_ATTACHED_PIC) != 0;
        // avg_frame_rate is the measured average; r_frame_rate the base rate guess.
        auto rate = detail::toRational(s.avg_frame_rate);
        if (!rate) {
            rate = detail::toRational(s.r_frame_rate);
        }
        if (rate && !info.attachedPicture) {
            info.frameRate = core::FrameRate(*rate);
        }
    } else if (info.kind == StreamKind::Audio) {
        info.sampleRate = par.sample_rate;
        info.channels = par.ch_layout.nb_channels;
        info.sampleFormat = nameOr(av_get_sample_fmt_name(static_cast<AVSampleFormat>(par.format)));
    }
    return info;
}

}  // namespace

const StreamInfo* MediaInfo::firstVideo() const noexcept {
    for (const auto& s : streams) {
        if (s.kind == StreamKind::Video && !s.attachedPicture) {
            return &s;
        }
    }
    return nullptr;
}

const StreamInfo* MediaInfo::firstAudio() const noexcept {
    for (const auto& s : streams) {
        if (s.kind == StreamKind::Audio) {
            return &s;
        }
    }
    return nullptr;
}

const char* toString(StreamKind kind) noexcept {
    switch (kind) {
    case StreamKind::Video: return "video";
    case StreamKind::Audio: return "audio";
    case StreamKind::Subtitle: return "subtitle";
    case StreamKind::Data: return "data";
    case StreamKind::Attachment: return "attachment";
    case StreamKind::Unknown: break;
    }
    return "unknown";
}

core::Result<MediaInfo> probeMedia(const std::filesystem::path& path, const core::CancellationToken& cancel) {
    if (path.empty()) {
        return Error{ErrorCode::InvalidArgument, "probeMedia: empty path"};
    }
    if (cancel.isCancelled()) {
        return Error{ErrorCode::Cancelled, "probeMedia: cancelled before start"};
    }
    const std::string url = detail::toUtf8(path);

    AVFormatContext* raw = avformat_alloc_context();
    if (!raw) {
        return Error{ErrorCode::Internal, "probeMedia: avformat_alloc_context failed"};
    }
    raw->interrupt_callback = detail::makeInterrupt(cancel);
    // On failure avformat_open_input frees the context and nulls `raw`.
    if (const int r = avformat_open_input(&raw, url.c_str(), nullptr, nullptr); r < 0) {
        if (cancel.isCancelled()) {
            return Error{ErrorCode::Cancelled, "probeMedia: cancelled while opening"};
        }
        return detail::makeError(r, "open '" + url + "'");
    }
    detail::InputContextPtr ctx(raw);

    if (const int r = avformat_find_stream_info(ctx.get(), nullptr); r < 0) {
        if (cancel.isCancelled()) {
            return Error{ErrorCode::Cancelled, "probeMedia: cancelled while reading stream info"};
        }
        return detail::makeError(r, "read stream info of '" + url + "'");
    }
    if (cancel.isCancelled()) {
        return Error{ErrorCode::Cancelled, "probeMedia: cancelled"};
    }

    MediaInfo info;
    if (ctx->iformat) {
        info.formatName = nameOr(ctx->iformat->name);
        info.formatLongName = nameOr(ctx->iformat->long_name);
    }
    info.duration = durationOf(ctx->duration, AVRational{1, AV_TIME_BASE});
    info.bitRate = ctx->bit_rate;
    info.streams.reserve(ctx->nb_streams);
    for (unsigned i = 0; i < ctx->nb_streams; ++i) {
        info.streams.push_back(describe(*ctx->streams[i]));
    }
    return info;
}

}  // namespace studio::media
