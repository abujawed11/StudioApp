#include "studio/media/Readers.h"

#include "StreamDecoder.h"

#include <algorithm>
#include <cstring>
#include <exception>

namespace studio::media {

namespace {

using core::Duration;
using core::Error;
using core::ErrorCode;

// Converts escaping exceptions (overflow on absurd timestamps, bad_alloc) into errors.
template <class F>
auto guarded(const char* what, F&& f) -> decltype(f()) {
    try {
        return f();
    } catch (const std::exception& e) {
        return Error{ErrorCode::Internal, std::string(what) + ": " + e.what()};
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// VideoReader

struct VideoReader::Impl {
    std::unique_ptr<detail::StreamDecoder> dec;
    StreamInfo info;
    VideoReaderOptions options;
    int outW = 0;
    int outH = 0;
    Duration fallbackDuration;

    detail::FramePtr frame;   // most recently decoded frame
    detail::FramePtr scaled;  // BGRA conversion target
    detail::SwsPtr sws;
    bool haveFrame = false;
    Duration frameTime;
    Duration frameDuration;

    std::optional<VideoFrame> lastReturned;
    int seeks = 0;

    [[nodiscard]] bool frameContains(Duration t) const {
        return haveFrame && frameTime <= t && t < frameTime + frameDuration;
    }

    core::Result<bool> decodeNext() {
        const Duration previousEnd = haveFrame ? frameTime + frameDuration : Duration{};
        auto r = dec->receive(frame.get());
        if (!r) {
            return r.error();
        }
        if (!r.value()) {
            haveFrame = false;
            return false;
        }
        frameTime = dec->timeOf(*frame).value_or(previousEnd);
        const auto d = frame->duration > 0 ? detail::durationOf(frame->duration, dec->stream().time_base) : std::nullopt;
        frameDuration = d && *d > Duration{} ? *d : fallbackDuration;
        haveFrame = true;
        return true;
    }

    core::Result<VideoFrame> convert() {
        av_frame_unref(scaled.get());
        scaled->format = AV_PIX_FMT_BGRA;
        scaled->width = outW;
        scaled->height = outH;
        if (const int r = sws_scale_frame(sws.get(), scaled.get(), frame.get()); r < 0) {
            return detail::makeError(r, "convert frame to BGRA");
        }
        VideoFrame out;
        out.time = core::SourceTime::fromOffset(frameTime);
        out.duration = frameDuration;
        out.width = outW;
        out.height = outH;
        out.stride = outW * 4;
        out.keyFrame = (frame->flags & AV_FRAME_FLAG_KEY) != 0;
        out.bgra.resize(static_cast<std::size_t>(out.stride) * static_cast<std::size_t>(outH));
        for (int y = 0; y < outH; ++y) {
            std::memcpy(out.bgra.data() + static_cast<std::size_t>(y) * out.stride,
                        scaled->data[0] + static_cast<std::ptrdiff_t>(y) * scaled->linesize[0],
                        static_cast<std::size_t>(out.stride));
        }
        av_frame_unref(scaled.get());
        lastReturned = out;
        return out;
    }
};

VideoReader::VideoReader(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
VideoReader::~VideoReader() = default;

core::Result<std::unique_ptr<VideoReader>> VideoReader::open(const std::filesystem::path& path,
                                                             const VideoReaderOptions& options,
                                                             const core::CancellationToken& cancel) {
    if ((options.width < 0 || options.height < 0) || ((options.width == 0) != (options.height == 0))) {
        return Error{ErrorCode::InvalidArgument, "VideoReader: give both output width and height, or neither"};
    }
    return guarded("VideoReader::open", [&]() -> core::Result<std::unique_ptr<VideoReader>> {
        auto dec = detail::StreamDecoder::open(path, AVMEDIA_TYPE_VIDEO, cancel);
        if (!dec) {
            return dec.error();
        }
        auto impl = std::make_unique<Impl>();
        impl->dec = std::move(dec).value();
        impl->info = detail::describeStream(impl->dec->stream());
        impl->options = options;
        const AVCodecContext& c = impl->dec->codec();
        if (c.width <= 0 || c.height <= 0) {
            return Error{ErrorCode::Unsupported, "VideoReader: stream has no frame size"};
        }
        impl->outW = options.width > 0 ? options.width : c.width;
        impl->outH = options.height > 0 ? options.height : c.height;
        impl->fallbackDuration = impl->info.frameRate
                                     ? core::frameStart(core::FrameIndex{1}, *impl->info.frameRate)
                                     : Duration::fromFlicks(core::kFlicksPerSecond / 30);
        impl->frame.reset(av_frame_alloc());
        impl->scaled.reset(av_frame_alloc());
        impl->sws.reset(sws_alloc_context());
        if (!impl->frame || !impl->scaled || !impl->sws) {
            return Error{ErrorCode::Internal, "VideoReader: allocation failed"};
        }
        impl->sws->flags = SWS_BILINEAR;
        return std::unique_ptr<VideoReader>(new VideoReader(std::move(impl)));
    });
}

const StreamInfo& VideoReader::stream() const noexcept { return impl_->info; }
int VideoReader::outputWidth() const noexcept { return impl_->outW; }
int VideoReader::outputHeight() const noexcept { return impl_->outH; }
int VideoReader::seekCount() const noexcept { return impl_->seeks; }

core::Result<std::optional<VideoFrame>> VideoReader::next() {
    return guarded("VideoReader::next", [&]() -> core::Result<std::optional<VideoFrame>> {
        auto r = impl_->decodeNext();
        if (!r) {
            return r.error();
        }
        if (!r.value()) {
            return std::optional<VideoFrame>{};
        }
        auto f = impl_->convert();
        if (!f) {
            return f.error();
        }
        return std::optional<VideoFrame>(std::move(f).value());
    });
}

core::Result<VideoFrame> VideoReader::frameAt(core::SourceTime t) {
    return guarded("VideoReader::frameAt", [&]() -> core::Result<VideoFrame> {
        Impl& m = *impl_;
        const Duration target = t.sinceOrigin();
        if (target < Duration{}) {
            return Error{ErrorCode::InvalidArgument, "frameAt: negative time"};
        }
        if (m.lastReturned && m.lastReturned->contains(t)) {
            return *m.lastReturned;
        }
        if (m.frameContains(target)) {
            return m.convert();
        }
        const bool forward =
            m.haveFrame && target >= m.frameTime && target - m.frameTime <= m.options.forwardDecodeLimit;
        if (!forward) {
            if (auto s = m.dec->seek(target); !s) {
                return s.error();
            }
            ++m.seeks;
            m.haveFrame = false;
        }
        for (;;) {
            auto r = m.decodeNext();
            if (!r) {
                return r.error();
            }
            if (!r.value()) {
                return Error{ErrorCode::NotFound, "frameAt: time is past the last frame"};
            }
            // Frames arrive in presentation order: the first one ending after the target
            // is the one on screen at the target (or the first frame, if target precedes it).
            if (m.frameTime + m.frameDuration > target) {
                return m.convert();
            }
        }
    });
}

// ---------------------------------------------------------------------------
// AudioReader

struct AudioReader::Impl {
    std::unique_ptr<detail::StreamDecoder> dec;
    StreamInfo info;
    int outRate = 0;
    int outChannels = 0;
    AVChannelLayout outLayout{};

    detail::FramePtr frame;
    detail::SwrPtr swr;
    AVChannelLayout inLayout{};
    int inFormat = -1;
    int inRate = 0;

    std::optional<Duration> anchor;    // source time of the first output sample since open/seek
    std::int64_t emitted = 0;          // output samples produced since the anchor
    std::optional<Duration> trimBefore;
    bool ended = false;

    ~Impl() {
        av_channel_layout_uninit(&outLayout);
        av_channel_layout_uninit(&inLayout);
    }

    core::Result<void> ensureResampler(const AVFrame& f) {
        if (swr && f.format == inFormat && f.sample_rate == inRate && av_channel_layout_compare(&f.ch_layout, &inLayout) == 0) {
            return {};
        }
        swr.reset();
        SwrContext* raw = nullptr;
        if (const int r = swr_alloc_set_opts2(&raw, &outLayout, AV_SAMPLE_FMT_FLT, outRate, &f.ch_layout,
                                              static_cast<AVSampleFormat>(f.format), f.sample_rate, 0, nullptr);
            r < 0) {
            return detail::makeError(r, "configure resampler");
        }
        swr.reset(raw);
        if (const int r = swr_init(swr.get()); r < 0) {
            return detail::makeError(r, "initialise resampler");
        }
        av_channel_layout_uninit(&inLayout);
        if (const int r = av_channel_layout_copy(&inLayout, &f.ch_layout); r < 0) {
            return detail::makeError(r, "copy channel layout");
        }
        inFormat = f.format;
        inRate = f.sample_rate;
        return {};
    }

    // Converts `in` (nullptr = drain the resampler) into interleaved float.
    core::Result<std::vector<float>> resample(const AVFrame* in) {
        if (!swr) {
            return std::vector<float>{};
        }
        const int inSamples = in ? in->nb_samples : 0;
        const int capacity = swr_get_out_samples(swr.get(), inSamples);
        if (capacity < 0) {
            return detail::makeError(capacity, "resampler size");
        }
        std::vector<float> out(static_cast<std::size_t>(capacity) * static_cast<std::size_t>(outChannels));
        std::uint8_t* outPlanes[1] = {reinterpret_cast<std::uint8_t*>(out.data())};
        const int n = swr_convert(swr.get(), outPlanes, capacity,
                                  in ? const_cast<const std::uint8_t**>(in->extended_data) : nullptr, inSamples);
        if (n < 0) {
            return detail::makeError(n, "resample");
        }
        out.resize(static_cast<std::size_t>(n) * static_cast<std::size_t>(outChannels));
        return out;
    }

    // Wraps converted samples as a block, applying the post-seek trim. nullopt if nothing remains.
    std::optional<AudioBlock> makeBlock(std::vector<float>&& samples) {
        const std::int64_t n = static_cast<std::int64_t>(samples.size()) / outChannels;
        const Duration start = anchor.value_or(Duration{}) + core::sampleStart(core::SampleIndex{emitted}, outRate);
        emitted += n;
        std::int64_t drop = 0;
        if (trimBefore) {
            if (*trimBefore > start) {
                drop = std::min<std::int64_t>(n, core::sampleAt(*trimBefore - start, outRate, core::Rounding::Up).value);
            }
            if (drop < n) {
                trimBefore.reset();
            }
        }
        if (drop >= n) {
            return std::nullopt;
        }
        AudioBlock block;
        block.time = core::SourceTime::fromOffset(start + core::sampleStart(core::SampleIndex{drop}, outRate));
        block.sampleRate = outRate;
        block.channels = outChannels;
        samples.erase(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(drop * outChannels));
        block.samples = std::move(samples);
        return block;
    }
};

AudioReader::AudioReader(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
AudioReader::~AudioReader() = default;

core::Result<std::unique_ptr<AudioReader>> AudioReader::open(const std::filesystem::path& path,
                                                             const AudioReaderOptions& options,
                                                             const core::CancellationToken& cancel) {
    if (options.sampleRate <= 0 || options.sampleRate > 768'000 || options.channels <= 0 || options.channels > 8) {
        return Error{ErrorCode::InvalidArgument, "AudioReader: unsupported output format"};
    }
    return guarded("AudioReader::open", [&]() -> core::Result<std::unique_ptr<AudioReader>> {
        auto dec = detail::StreamDecoder::open(path, AVMEDIA_TYPE_AUDIO, cancel);
        if (!dec) {
            return dec.error();
        }
        auto impl = std::make_unique<Impl>();
        impl->dec = std::move(dec).value();
        impl->info = detail::describeStream(impl->dec->stream());
        impl->outRate = options.sampleRate;
        impl->outChannels = options.channels;
        av_channel_layout_default(&impl->outLayout, options.channels);
        impl->frame.reset(av_frame_alloc());
        if (!impl->frame) {
            return Error{ErrorCode::Internal, "AudioReader: allocation failed"};
        }
        return std::unique_ptr<AudioReader>(new AudioReader(std::move(impl)));
    });
}

const StreamInfo& AudioReader::stream() const noexcept { return impl_->info; }
int AudioReader::sampleRate() const noexcept { return impl_->outRate; }
int AudioReader::channels() const noexcept { return impl_->outChannels; }

core::Result<std::optional<AudioBlock>> AudioReader::next() {
    return guarded("AudioReader::next", [&]() -> core::Result<std::optional<AudioBlock>> {
        Impl& m = *impl_;
        while (!m.ended) {
            auto r = m.dec->receive(m.frame.get());
            if (!r) {
                return r.error();
            }
            if (!r.value()) {
                m.ended = true;  // drain what the resampler still holds
                auto tail = m.resample(nullptr);
                if (!tail) {
                    return tail.error();
                }
                if (auto block = m.makeBlock(std::move(tail).value())) {
                    return std::optional<AudioBlock>(std::move(block));
                }
                break;
            }
            if (auto s = m.ensureResampler(*m.frame); !s) {
                return s.error();
            }
            if (!m.anchor) {
                m.anchor = m.dec->timeOf(*m.frame).value_or(Duration{});
                m.emitted = 0;
            }
            auto samples = m.resample(m.frame.get());
            if (!samples) {
                return samples.error();
            }
            if (auto block = m.makeBlock(std::move(samples).value())) {
                return std::optional<AudioBlock>(std::move(block));
            }
        }
        return std::optional<AudioBlock>{};
    });
}

core::Result<void> AudioReader::seek(core::SourceTime t) {
    return guarded("AudioReader::seek", [&]() -> core::Result<void> {
        Impl& m = *impl_;
        const Duration target = t.sinceOrigin();
        if (target < Duration{}) {
            return Error{ErrorCode::InvalidArgument, "seek: negative time"};
        }
        if (auto s = m.dec->seek(target); !s) {
            return s;
        }
        m.swr.reset();  // drop samples buffered from before the seek
        m.anchor.reset();
        m.emitted = 0;
        m.trimBefore = target;
        m.ended = false;
        return {};
    });
}

}  // namespace studio::media
