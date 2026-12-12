#include "StreamDecoder.h"

namespace studio::media::detail {

using core::Error;
using core::ErrorCode;

core::Result<std::unique_ptr<StreamDecoder>> StreamDecoder::open(const std::filesystem::path& path, AVMediaType type,
                                                                 const core::CancellationToken& cancel) {
    if (path.empty()) {
        return Error{ErrorCode::InvalidArgument, "open decoder: empty path"};
    }
    if (cancel.isCancelled()) {
        return Error{ErrorCode::Cancelled, "open decoder: cancelled before start"};
    }
    std::unique_ptr<StreamDecoder> d(new StreamDecoder());
    d->cancel_ = cancel;
    const std::string url = toUtf8(path);

    AVFormatContext* raw = avformat_alloc_context();
    if (!raw) {
        return Error{ErrorCode::Internal, "avformat_alloc_context failed"};
    }
    raw->interrupt_callback = makeInterrupt(d->cancel_);
    if (const int r = avformat_open_input(&raw, url.c_str(), nullptr, nullptr); r < 0) {  // frees raw on failure
        return cancel.isCancelled() ? Error{ErrorCode::Cancelled, "open decoder: cancelled"}
                                    : makeError(r, "open '" + url + "'");
    }
    d->fmt_.reset(raw);
    if (const int r = avformat_find_stream_info(d->fmt_.get(), nullptr); r < 0) {
        return cancel.isCancelled() ? Error{ErrorCode::Cancelled, "open decoder: cancelled"}
                                    : makeError(r, "read stream info of '" + url + "'");
    }

    const int index = av_find_best_stream(d->fmt_.get(), type, -1, -1, nullptr, 0);
    if (index < 0) {
        return Error{ErrorCode::NotFound,
                     std::string("no ") + (type == AVMEDIA_TYPE_VIDEO ? "video" : "audio") + " stream in '" + url + "'"};
    }
    d->index_ = index;
    // Only the chosen stream is demuxed; the others are dropped inside FFmpeg.
    for (unsigned i = 0; i < d->fmt_->nb_streams; ++i) {
        d->fmt_->streams[i]->discard = static_cast<int>(i) == index ? AVDISCARD_DEFAULT : AVDISCARD_ALL;
    }

    const AVStream* st = d->fmt_->streams[index];
    const AVCodec* codec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!codec) {
        return Error{ErrorCode::Unsupported,
                     std::string("no decoder for ") + avcodec_get_name(st->codecpar->codec_id) + " in this FFmpeg build"};
    }
    d->dec_.reset(avcodec_alloc_context3(codec));
    if (!d->dec_) {
        return Error{ErrorCode::Internal, "avcodec_alloc_context3 failed"};
    }
    if (const int r = avcodec_parameters_to_context(d->dec_.get(), st->codecpar); r < 0) {
        return makeError(r, "copy decoder parameters");
    }
    d->dec_->pkt_timebase = st->time_base;
    d->dec_->thread_count = 0;  // automatic
    if (const int r = avcodec_open2(d->dec_.get(), codec, nullptr); r < 0) {
        return makeError(r, std::string("open ") + codec->name + " decoder");
    }
    d->pkt_.reset(av_packet_alloc());
    if (!d->pkt_) {
        return Error{ErrorCode::Internal, "av_packet_alloc failed"};
    }
    d->origin_ = durationOf(d->fmt_->start_time, AVRational{1, AV_TIME_BASE}).value_or(core::Duration{});
    return d;
}

core::Result<void> StreamDecoder::sendNextPacket() {
    for (;;) {
        if (cancel_.isCancelled()) {
            return Error{ErrorCode::Cancelled, "decode cancelled"};
        }
        const int r = av_read_frame(fmt_.get(), pkt_.get());
        if (r == AVERROR_EOF) {
            demuxEnded_ = true;
            if (const int s = avcodec_send_packet(dec_.get(), nullptr); s < 0 && s != AVERROR_EOF) {
                return makeError(s, "flush decoder");
            }
            return {};
        }
        if (r < 0) {
            return cancel_.isCancelled() ? Error{ErrorCode::Cancelled, "decode cancelled"} : makeError(r, "read packet");
        }
        if (pkt_->stream_index != index_) {
            av_packet_unref(pkt_.get());
            continue;
        }
        const int s = avcodec_send_packet(dec_.get(), pkt_.get());
        av_packet_unref(pkt_.get());
        if (s == AVERROR_INVALIDDATA) {
            ++corruptPackets_;  // damaged packet: skip it, keep decoding
            continue;
        }
        if (s < 0) {
            return makeError(s, "send packet to decoder");
        }
        return {};
    }
}

core::Result<bool> StreamDecoder::receive(AVFrame* out) {
    av_frame_unref(out);
    for (;;) {
        const int r = avcodec_receive_frame(dec_.get(), out);
        if (r == 0) {
            return true;
        }
        if (r == AVERROR_EOF) {
            return false;
        }
        if (r != AVERROR(EAGAIN)) {
            return makeError(r, "decode frame");
        }
        if (demuxEnded_) {
            return false;  // drained (decoder reported EAGAIN after flush; treat as end)
        }
        if (auto s = sendNextPacket(); !s) {
            return s.error();
        }
    }
}

core::Result<void> StreamDecoder::seek(core::Duration target) {
    const AVStream& st = stream();
    const auto tb = toRational(st.time_base);
    if (!tb) {
        return Error{ErrorCode::Unsupported, "stream has no valid time base"};
    }
    std::int64_t ts = 0;
    try {
        ts = (target + origin_).toTicks(*tb, core::Rounding::Down);
    } catch (const std::exception& e) {
        return Error{ErrorCode::InvalidArgument, std::string("seek target out of range: ") + e.what()};
    }
    // Keyframe at or before ts; if the container cannot do that, fall back to the legacy API.
    int r = avformat_seek_file(fmt_.get(), index_, INT64_MIN, ts, ts, 0);
    if (r < 0) {
        r = av_seek_frame(fmt_.get(), index_, ts, AVSEEK_FLAG_BACKWARD);
    }
    if (r < 0) {
        return cancel_.isCancelled() ? Error{ErrorCode::Cancelled, "seek cancelled"} : makeError(r, "seek");
    }
    avcodec_flush_buffers(dec_.get());
    demuxEnded_ = false;
    return {};
}

std::optional<core::Duration> StreamDecoder::timeOf(const AVFrame& frame) const {
    const auto t = durationOf(frame.best_effort_timestamp, stream().time_base);
    if (!t) {
        return std::nullopt;
    }
    try {
        return *t - origin_;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

}  // namespace studio::media::detail
