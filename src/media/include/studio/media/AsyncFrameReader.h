#pragma once

// Decodes video frames on a worker thread for interactive scrubbing.
//
// Requests are "latest wins": at most one request waits while another decodes,
// and a newer request replaces a waiting one. The backlog is therefore bounded
// no matter how fast the playhead moves.

#include "studio/media/Readers.h"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace studio::media {

class AsyncFrameReader {
public:
    // Called on the worker thread with the id returned by request().
    using Callback = std::function<void(std::uint64_t requestId, core::Result<VideoFrame> frame)>;

    AsyncFrameReader(std::unique_ptr<VideoReader> reader, Callback callback);
    // Waits for the decode in progress (if any) and stops the worker. No callbacks after it returns.
    ~AsyncFrameReader();
    AsyncFrameReader(const AsyncFrameReader&) = delete;
    AsyncFrameReader& operator=(const AsyncFrameReader&) = delete;

    // Asks for the frame shown at `t`. Returns the request id (increasing).
    std::uint64_t request(core::SourceTime t);

    [[nodiscard]] const StreamInfo& stream() const noexcept { return stream_; }
    // Requests replaced before they started decoding (diagnostics/tests).
    [[nodiscard]] std::uint64_t droppedRequests() const;

private:
    void run();

    std::unique_ptr<VideoReader> reader_;
    StreamInfo stream_;
    Callback callback_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<std::pair<std::uint64_t, core::SourceTime>> pending_;
    std::uint64_t nextId_ = 1;
    std::uint64_t dropped_ = 0;
    bool stop_ = false;
    std::thread worker_;  // last: starts after everything above is initialised
};

}  // namespace studio::media
