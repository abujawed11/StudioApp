#include "studio/playback/PlaybackEngine.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <stdexcept>

namespace studio::playback {

using core::Duration;
using core::Error;
using core::ErrorCode;
using core::SourceTime;

namespace {
std::size_t ringSamples(const audio::AudioSink& sink) {
    return static_cast<std::size_t>(sink.sampleRate()) * static_cast<std::size_t>(sink.channels()) *
           PlaybackEngine::kAudioRingMilliseconds / 1000;
}
}  // namespace

PlaybackEngine::PlaybackEngine(std::unique_ptr<media::VideoReader> video, std::unique_ptr<media::AudioReader> audio,
                               std::unique_ptr<audio::AudioSink> sink, Duration length)
    : video_(std::move(video)),
      audio_(std::move(audio)),
      sink_(std::move(sink)),
      length_(length),
      ring_(sink_ ? ringSamples(*sink_) : 1) {
    if (!sink_) throw std::invalid_argument("PlaybackEngine needs an audio sink");
    if (!video_ && !audio_) throw std::invalid_argument("PlaybackEngine needs video or audio");
    if (audio_ && (audio_->sampleRate() != sink_->sampleRate() || audio_->channels() != sink_->channels())) {
        throw std::invalid_argument("PlaybackEngine: audio reader format must match the sink");
    }
}

PlaybackEngine::~PlaybackEngine() {
    pause();
}

void PlaybackEngine::setError(Error e) {
    std::lock_guard lock(statsMutex_);
    if (!error_) error_ = std::move(e);
}

std::optional<Error> PlaybackEngine::error() const {
    std::lock_guard lock(statsMutex_);
    return error_;
}

PlaybackStats PlaybackEngine::stats() const {
    std::lock_guard lock(statsMutex_);
    PlaybackStats s = stats_;
    s.audioUnderrunFrames = underrun_.load();
    return s;
}

void PlaybackEngine::stopWorkers() {
    stopWorkers_ = true;
    videoCv_.notify_all();
    audioCv_.notify_all();
    if (videoThread_.joinable()) videoThread_.join();
    if (audioThread_.joinable()) audioThread_.join();
    stopWorkers_ = false;
}

core::Result<void> PlaybackEngine::play(SourceTime from) {
    pause();
    if (from < SourceTime::origin()) from = SourceTime::origin();
    if (from.sinceOrigin() >= length_) return Error{ErrorCode::InvalidArgument, "play: start is at or past the end"};

    start_ = from;
    pausedAt_ = from;
    {
        std::lock_guard lock(videoMutex_);
        queue_.clear();
        videoEnded_ = !video_;
        lastShown_.reset();
    }
    ring_.reset();
    carry_.clear();
    audioEnded_ = !audio_;

    // Audio: seek, then prefill the ring on this thread so the device starts with data.
    if (audio_) {
        if (auto r = audio_->seek(from); !r) return r.error();
        const std::size_t prefill = static_cast<std::size_t>(sink_->sampleRate()) * sink_->channels() *
                                    kAudioPrefillMilliseconds / 1000;
        while (!audioEnded_ && ring_.available() < prefill) {
            if (!decodeAudioInto(carry_)) break;
        }
        audioThread_ = std::thread([this] { audioLoop(); });
    }

    // Video: the worker seeks and decodes ahead; wait for the first frame.
    if (video_) {
        videoThread_ = std::thread([this, from] { videoLoop(from); });
        std::unique_lock lock(videoMutex_);
        if (!videoCv_.wait_for(lock, std::chrono::seconds(5), [this] { return !queue_.empty() || videoEnded_; })) {
            lock.unlock();
            stopWorkers();
            return Error{ErrorCode::IoError, "play: the first video frame took too long to decode"};
        }
    }

    if (auto r = sink_->start([this](float* out, std::size_t frames) { return pull(out, frames); }); !r) {
        stopWorkers();
        return r.error();
    }
    playing_ = true;
    return {};
}

void PlaybackEngine::pause() {
    if (playing_) {
        pausedAt_ = position();
        playing_ = false;
    }
    sink_->stop();
    stopWorkers();
}

SourceTime PlaybackEngine::position() const {
    if (!playing_) return pausedAt_;
    const Duration played = core::sampleStart(core::SampleIndex{sink_->playedFrames()}, sink_->sampleRate());
    const SourceTime t = start_ + played;
    const SourceTime end = SourceTime::fromOffset(length_);
    return t < end ? t : end;
}

bool PlaybackEngine::finished() const {
    return position().sinceOrigin() >= length_;
}

std::optional<media::VideoFrame> PlaybackEngine::frameForPosition() {
    const SourceTime now = position();
    std::optional<media::VideoFrame> due;
    std::size_t skipped = 0;
    {
        std::lock_guard lock(videoMutex_);
        // Take every frame that has started by now; only the newest is shown. The first frame
        // after play() shows immediately, even if the clock has not reached it.
        while (!queue_.empty()) {
            const bool firstAfterPlay = !due && !lastShown_;
            if (!firstAfterPlay && queue_.front().time > now) break;
            if (due) ++skipped;
            due = std::move(queue_.front());
            queue_.pop_front();
        }
        if (due) lastShown_ = due->time;
    }
    if (due) videoCv_.notify_all();  // room in the queue
    std::lock_guard lock(statsMutex_);
    stats_.framesDropped += static_cast<std::int64_t>(skipped);
    if (due) ++stats_.framesShown;
    return due;
}

void PlaybackEngine::videoLoop(SourceTime from) {
    auto push = [this](media::VideoFrame&& f) {
        std::unique_lock lock(videoMutex_);
        videoCv_.wait(lock, [this] { return stopWorkers_ || queue_.size() < kVideoQueueCapacity; });
        if (stopWorkers_) return false;
        queue_.push_back(std::move(f));
        {
            std::lock_guard s(statsMutex_);
            stats_.maxQueuedFrames = std::max(stats_.maxQueuedFrames, queue_.size());
        }
        videoCv_.notify_all();
        return true;
    };
    auto finish = [this] {
        std::lock_guard lock(videoMutex_);
        videoEnded_ = true;
        videoCv_.notify_all();
    };

    auto first = video_->frameAt(from);
    if (!first) {
        if (first.error().code != ErrorCode::NotFound) setError(first.error());
        finish();
        return;
    }
    if (!push(std::move(first).value())) return;
    while (!stopWorkers_) {
        auto next = video_->next();
        if (!next) {
            setError(next.error());
            break;
        }
        if (!next.value() || next.value()->time.sinceOrigin() >= length_) break;
        if (!push(std::move(*next.value()))) return;
    }
    finish();
}

// Decodes one audio block into the ring (keeping what does not fit in `carry`).
// Returns false at the end of the stream or on error.
bool PlaybackEngine::decodeAudioInto(std::vector<float>& carry) {
    if (!carry.empty()) {
        const std::size_t n = ring_.write(carry.data(), carry.size());
        carry.erase(carry.begin(), carry.begin() + static_cast<std::ptrdiff_t>(n));
        return true;
    }
    auto block = audio_->next();
    if (!block) {
        setError(block.error());
        audioEnded_ = true;
        return false;
    }
    if (!block.value() || block.value()->time.sinceOrigin() >= length_) {
        audioEnded_ = true;
        return false;
    }
    auto& samples = block.value()->samples;
    const std::size_t n = ring_.write(samples.data(), samples.size());
    carry.assign(samples.begin() + static_cast<std::ptrdiff_t>(n), samples.end());
    return true;
}

void PlaybackEngine::audioLoop() {
    std::unique_lock lock(audioMutex_);
    while (!stopWorkers_ && !audioEnded_) {
        // Keep the ring at least half full; wake every 10 ms to top it up.
        if (ring_.available() >= ring_.capacity() / 2 && carry_.empty()) {
            audioCv_.wait_for(lock, std::chrono::milliseconds(10), [this] { return stopWorkers_.load(); });
            continue;
        }
        if (ring_.space() == 0) {
            audioCv_.wait_for(lock, std::chrono::milliseconds(5), [this] { return stopWorkers_.load(); });
            continue;
        }
        lock.unlock();
        decodeAudioInto(carry_);
        lock.lock();
    }
}

std::size_t PlaybackEngine::pull(float* out, std::size_t frames) {
    const auto channels = static_cast<std::size_t>(sink_->channels());
    if (!audio_) return 0;
    const std::size_t got = ring_.read(out, frames * channels) / channels;
    if (got < frames && !audioEnded_) underrun_ += static_cast<std::int64_t>(frames - got);
    return got;
}

// ---------------------------------------------------------------------------

core::Result<OpenedPlayback> openPlayback(const std::filesystem::path& path, const media::MediaInfo& info) {
    OpenedPlayback out;
    std::unique_ptr<audio::AudioSink> sink;
    if (info.firstAudio()) {
        auto device = audio::openDefaultOutput();
        if (device) {
            sink = std::move(device).value();
        } else {
            out.audioNote = "No audio output device is available (" + device.error().message + "); playing without sound.";
        }
    }
    if (!sink) sink = audio::makeSilentClock();

    std::unique_ptr<media::AudioReader> audioReader;
    if (info.firstAudio() && out.audioNote.empty()) {
        auto r = media::AudioReader::open(path, {sink->sampleRate(), sink->channels()});
        if (!r) return r.error();
        audioReader = std::move(r).value();
    }
    std::unique_ptr<media::VideoReader> videoReader;
    if (info.firstVideo()) {
        auto r = media::VideoReader::open(path);
        if (!r) return r.error();
        videoReader = std::move(r).value();
    }
    if (!audioReader && !videoReader) return Error{ErrorCode::Unsupported, "nothing to play"};

    std::optional<Duration> length;
    if (const auto* v = info.firstVideo(); v && v->duration) length = v->duration;
    if (!length) length = info.duration;
    if (!length || *length <= Duration{}) return Error{ErrorCode::Unsupported, "the media has no known length"};

    out.engine = std::make_unique<PlaybackEngine>(std::move(videoReader), std::move(audioReader), std::move(sink), *length);
    return out;
}

}  // namespace studio::playback
