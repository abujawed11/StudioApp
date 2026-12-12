#include "studio/media/TestPattern.h"

#include "Ffmpeg.h"

#include <cmath>
#include <exception>
#include <limits>
#include <numbers>
#include <system_error>

namespace studio::media {

namespace {

using core::Error;
using core::ErrorCode;

struct Track {
    AVStream* stream = nullptr;
    detail::CodecContextPtr encoder;
    detail::FramePtr frame;
    std::int64_t nextPts = 0;   // in encoder time base
    std::int64_t totalUnits = 0; // frames (video) or samples (audio)
    bool finished = false;
};

core::Result<void> addVideo(AVFormatContext* oc, const TestPatternSpec& spec, Track& t) {
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    if (!codec) {
        return Error{ErrorCode::Unsupported, "MPEG-4 encoder not available in this FFmpeg build"};
    }
    const core::Rational fps = spec.frameRate.framesPerSecond();
    if (fps.num() > std::numeric_limits<int>::max() || fps.den() > std::numeric_limits<int>::max()) {
        return Error{ErrorCode::InvalidArgument, "frame rate out of range"};
    }
    t.encoder.reset(avcodec_alloc_context3(codec));
    if (!t.encoder) {
        return Error{ErrorCode::Internal, "avcodec_alloc_context3 failed"};
    }
    AVCodecContext* enc = t.encoder.get();
    enc->width = spec.width;
    enc->height = spec.height;
    enc->pix_fmt = AV_PIX_FMT_YUV420P;
    enc->time_base = AVRational{static_cast<int>(fps.den()), static_cast<int>(fps.num())};
    enc->framerate = AVRational{static_cast<int>(fps.num()), static_cast<int>(fps.den())};
    enc->gop_size = static_cast<int>(spec.frameRate.nominal());  // a keyframe every second
    enc->max_b_frames = 0;
    enc->bit_rate = 2'000'000;
    if (oc->oformat->flags & AVFMT_GLOBALHEADER) {
        enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    if (const int r = avcodec_open2(enc, codec, nullptr); r < 0) {
        return detail::makeError(r, "open MPEG-4 encoder");
    }
    t.stream = avformat_new_stream(oc, nullptr);
    if (!t.stream) {
        return Error{ErrorCode::Internal, "avformat_new_stream failed"};
    }
    t.stream->time_base = enc->time_base;
    t.stream->avg_frame_rate = enc->framerate;
    if (const int r = avcodec_parameters_from_context(t.stream->codecpar, enc); r < 0) {
        return detail::makeError(r, "copy video codec parameters");
    }
    t.frame.reset(av_frame_alloc());
    if (!t.frame) {
        return Error{ErrorCode::Internal, "av_frame_alloc failed"};
    }
    t.frame->format = enc->pix_fmt;
    t.frame->width = enc->width;
    t.frame->height = enc->height;
    if (const int r = av_frame_get_buffer(t.frame.get(), 0); r < 0) {
        return detail::makeError(r, "allocate video frame");
    }
    t.totalUnits = core::frameAt(spec.duration, spec.frameRate, core::Rounding::Up).value;
    return {};
}

core::Result<void> addAudio(AVFormatContext* oc, const TestPatternSpec& spec, Track& t) {
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (!codec) {
        return Error{ErrorCode::Unsupported, "AAC encoder not available in this FFmpeg build"};
    }
    t.encoder.reset(avcodec_alloc_context3(codec));
    if (!t.encoder) {
        return Error{ErrorCode::Internal, "avcodec_alloc_context3 failed"};
    }
    AVCodecContext* enc = t.encoder.get();
    enc->sample_fmt = AV_SAMPLE_FMT_FLTP;  // the native AAC encoder's only input format
    enc->sample_rate = spec.sampleRate;
    av_channel_layout_default(&enc->ch_layout, spec.channels);
    enc->bit_rate = 128'000;
    enc->time_base = AVRational{1, spec.sampleRate};
    if (oc->oformat->flags & AVFMT_GLOBALHEADER) {
        enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    if (const int r = avcodec_open2(enc, codec, nullptr); r < 0) {
        return detail::makeError(r, "open AAC encoder");
    }
    t.stream = avformat_new_stream(oc, nullptr);
    if (!t.stream) {
        return Error{ErrorCode::Internal, "avformat_new_stream failed"};
    }
    t.stream->time_base = enc->time_base;
    if (const int r = avcodec_parameters_from_context(t.stream->codecpar, enc); r < 0) {
        return detail::makeError(r, "copy audio codec parameters");
    }
    t.frame.reset(av_frame_alloc());
    if (!t.frame) {
        return Error{ErrorCode::Internal, "av_frame_alloc failed"};
    }
    t.frame->format = enc->sample_fmt;
    t.frame->sample_rate = enc->sample_rate;
    t.frame->nb_samples = enc->frame_size > 0 ? enc->frame_size : 1024;
    if (const int r = av_channel_layout_copy(&t.frame->ch_layout, &enc->ch_layout); r < 0) {
        return detail::makeError(r, "copy channel layout");
    }
    if (const int r = av_frame_get_buffer(t.frame.get(), 0); r < 0) {
        return detail::makeError(r, "allocate audio frame");
    }
    t.totalUnits = core::sampleAt(spec.duration, spec.sampleRate, core::Rounding::Up).value;
    return {};
}

// Frame n: a horizontal gradient that scrolls, with a bright vertical bar moving right.
void fillVideo(AVFrame* f, std::int64_t n) {
    const int w = f->width;
    const int h = f->height;
    const int bar = static_cast<int>((n * 8) % w);
    for (int y = 0; y < h; ++y) {
        std::uint8_t* row = f->data[0] + static_cast<std::ptrdiff_t>(y) * f->linesize[0];
        for (int x = 0; x < w; ++x) {
            const bool inBar = x >= bar && x < bar + 16;
            row[x] = inBar ? 235 : static_cast<std::uint8_t>(16 + (x + y + n * 4) % 200);
        }
    }
    for (int y = 0; y < h / 2; ++y) {
        std::uint8_t* u = f->data[1] + static_cast<std::ptrdiff_t>(y) * f->linesize[1];
        std::uint8_t* v = f->data[2] + static_cast<std::ptrdiff_t>(y) * f->linesize[2];
        for (int x = 0; x < w / 2; ++x) {
            u[x] = static_cast<std::uint8_t>(96 + (y * 64) / (h / 2));
            v[x] = static_cast<std::uint8_t>(96 + (x * 64) / (w / 2));
        }
    }
    f->pts = n;
}

// Channel c carries toneHz * (c + 1), so channels are distinguishable.
void fillAudio(AVFrame* f, std::int64_t firstSample, int samples, int sampleRate, double toneHz) {
    f->nb_samples = samples;
    const int channels = f->ch_layout.nb_channels;
    for (int c = 0; c < channels; ++c) {
        auto* out = reinterpret_cast<float*>(f->data[c]);
        const double hz = toneHz * (c + 1);
        for (int i = 0; i < samples; ++i) {
            const double t = static_cast<double>(firstSample + i) / sampleRate;
            out[i] = static_cast<float>(0.25 * std::sin(2.0 * std::numbers::pi * hz * t));
        }
    }
    f->pts = firstSample;
}

// Sends `frame` (nullptr = flush) and writes every packet the encoder returns.
core::Result<void> encode(AVFormatContext* oc, Track& t, const AVFrame* frame, AVPacket* pkt) {
    if (const int r = avcodec_send_frame(t.encoder.get(), frame); r < 0) {
        return detail::makeError(r, "send frame to encoder");
    }
    for (;;) {
        const int r = avcodec_receive_packet(t.encoder.get(), pkt);
        if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) {
            return {};
        }
        if (r < 0) {
            return detail::makeError(r, "receive packet from encoder");
        }
        av_packet_rescale_ts(pkt, t.encoder->time_base, t.stream->time_base);
        pkt->stream_index = t.stream->index;
        if (const int w = av_interleaved_write_frame(oc, pkt); w < 0) {  // unrefs pkt
            return detail::makeError(w, "write packet");
        }
    }
}

core::Result<void> step(AVFormatContext* oc, Track& t, bool isVideo, const TestPatternSpec& spec, AVPacket* pkt) {
    if (t.nextPts >= t.totalUnits) {
        t.finished = true;
        return encode(oc, t, nullptr, pkt);  // flush
    }
    if (const int r = av_frame_make_writable(t.frame.get()); r < 0) {
        return detail::makeError(r, "make frame writable");
    }
    if (isVideo) {
        fillVideo(t.frame.get(), t.nextPts);
        t.nextPts += 1;
    } else {
        const std::int64_t remaining = t.totalUnits - t.nextPts;
        const int capacity = t.encoder->frame_size > 0 ? t.encoder->frame_size : 1024;
        const int n = static_cast<int>(remaining < capacity ? remaining : capacity);
        fillAudio(t.frame.get(), t.nextPts, n, spec.sampleRate, spec.toneHz);
        t.nextPts += n;
    }
    return encode(oc, t, t.frame.get(), pkt);
}

core::Result<void> writeImpl(const std::string& url, const TestPatternSpec& spec, const core::CancellationToken& cancel) {
    AVFormatContext* rawOc = nullptr;
    if (const int r = avformat_alloc_output_context2(&rawOc, nullptr, nullptr, url.c_str()); r < 0 || !rawOc) {
        return detail::makeError(r < 0 ? r : AVERROR_MUXER_NOT_FOUND, "choose container for '" + url + "'");
    }
    detail::OutputContextPtr oc(rawOc);
    oc->interrupt_callback = detail::makeInterrupt(cancel);

    Track video;
    Track audio;
    if (spec.video) {
        if (auto r = addVideo(oc.get(), spec, video); !r) return r;
    }
    if (spec.audio) {
        if (auto r = addAudio(oc.get(), spec, audio); !r) return r;
    }

    if (!(oc->oformat->flags & AVFMT_NOFILE)) {
        if (const int r = avio_open2(&oc->pb, url.c_str(), AVIO_FLAG_WRITE, &oc->interrupt_callback, nullptr); r < 0) {
            return detail::makeError(r, "create '" + url + "'");
        }
    }
    if (const int r = avformat_write_header(oc.get(), nullptr); r < 0) {
        return detail::makeError(r, "write container header");
    }

    detail::PacketPtr pkt(av_packet_alloc());
    if (!pkt) {
        return Error{ErrorCode::Internal, "av_packet_alloc failed"};
    }
    video.finished = !spec.video;
    audio.finished = !spec.audio;
    while (!video.finished || !audio.finished) {
        if (cancel.isCancelled()) {
            return Error{ErrorCode::Cancelled, "writeTestPattern: cancelled"};
        }
        // Interleave by presentation time: feed whichever track is behind.
        const bool pickVideo =
            !video.finished && (audio.finished || av_compare_ts(video.nextPts, video.encoder->time_base, audio.nextPts,
                                                                audio.encoder->time_base) <= 0);
        Track& t = pickVideo ? video : audio;
        if (auto r = step(oc.get(), t, pickVideo, spec, pkt.get()); !r) return r;
    }

    if (const int r = av_write_trailer(oc.get()); r < 0) {
        return detail::makeError(r, "write container trailer");
    }
    if (oc->pb && !(oc->oformat->flags & AVFMT_NOFILE)) {
        if (const int r = avio_closep(&oc->pb); r < 0) {
            return detail::makeError(r, "close '" + url + "'");
        }
    }
    return {};
}

}  // namespace

core::Result<void> writeTestPattern(const std::filesystem::path& path, const TestPatternSpec& spec,
                                    const core::CancellationToken& cancel) {
    if (path.empty()) {
        return Error{ErrorCode::InvalidArgument, "writeTestPattern: empty path"};
    }
    if (!spec.video && !spec.audio) {
        return Error{ErrorCode::InvalidArgument, "writeTestPattern: no streams requested"};
    }
    if (spec.video && (spec.width <= 0 || spec.height <= 0 || spec.width % 2 || spec.height % 2)) {
        return Error{ErrorCode::InvalidArgument, "writeTestPattern: width and height must be positive and even"};
    }
    if (spec.audio && (spec.sampleRate <= 0 || spec.channels <= 0 || spec.channels > 8)) {
        return Error{ErrorCode::InvalidArgument, "writeTestPattern: invalid audio format"};
    }
    if (spec.duration <= core::Duration{}) {
        return Error{ErrorCode::InvalidArgument, "writeTestPattern: duration must be positive"};
    }
    if (cancel.isCancelled()) {
        return Error{ErrorCode::Cancelled, "writeTestPattern: cancelled before start"};
    }

    core::Result<void> result = [&]() -> core::Result<void> {
        try {
            return writeImpl(detail::toUtf8(path), spec, cancel);
        } catch (const std::exception& e) {
            return Error{ErrorCode::Internal, std::string("writeTestPattern: ") + e.what()};
        }
    }();
    if (!result) {
        std::error_code ec;
        std::filesystem::remove(path, ec);  // never leave a truncated file behind
    }
    return result;
}

}  // namespace studio::media
