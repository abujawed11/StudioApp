#include "studio/media/AsyncFrameReader.h"

#include <exception>
#include <stdexcept>

namespace studio::media {

AsyncFrameReader::AsyncFrameReader(std::unique_ptr<VideoReader> reader, Callback callback)
    : reader_(std::move(reader)), stream_(reader_ ? reader_->stream() : StreamInfo{}), callback_(std::move(callback)) {
    if (!reader_ || !callback_) {
        throw std::invalid_argument("AsyncFrameReader needs a reader and a callback");
    }
    worker_ = std::thread([this] { run(); });
}

AsyncFrameReader::~AsyncFrameReader() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
        pending_.reset();
    }
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

std::uint64_t AsyncFrameReader::request(core::SourceTime t) {
    std::uint64_t id = 0;
    {
        std::lock_guard lock(mutex_);
        id = nextId_++;
        if (pending_) ++dropped_;
        pending_.emplace(id, t);
    }
    wake_.notify_one();
    return id;
}

std::uint64_t AsyncFrameReader::droppedRequests() const {
    std::lock_guard lock(mutex_);
    return dropped_;
}

void AsyncFrameReader::run() {
    for (;;) {
        std::pair<std::uint64_t, core::SourceTime> job;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || pending_.has_value(); });
            if (stop_) return;
            job = *pending_;
            pending_.reset();
        }
        core::Result<VideoFrame> frame = reader_->frameAt(job.second);
        try {
            callback_(job.first, std::move(frame));
        } catch (const std::exception&) {
            // A throwing callback must not take the worker down; the next request still runs.
        }
    }
}

}  // namespace studio::media
