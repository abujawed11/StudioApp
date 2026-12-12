#pragma once

// Single-producer / single-consumer ring of float samples. Lock-free: one thread
// writes (the decoder), one thread reads (the audio device thread). reset() only
// while neither side is active.

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace studio::audio {

class SampleRing {
public:
    explicit SampleRing(std::size_t capacity) : buffer_(capacity) {}

    [[nodiscard]] std::size_t capacity() const noexcept { return buffer_.size(); }
    [[nodiscard]] std::size_t available() const noexcept {
        return static_cast<std::size_t>(write_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire));
    }
    [[nodiscard]] std::size_t space() const noexcept { return capacity() - available(); }

    // Writes up to n samples; returns how many fit.
    std::size_t write(const float* data, std::size_t n) noexcept {
        const std::uint64_t w = write_.load(std::memory_order_relaxed);
        const std::uint64_t r = read_.load(std::memory_order_acquire);
        n = std::min(n, capacity() - static_cast<std::size_t>(w - r));
        copy(data, n, w, /*toRing=*/true);
        write_.store(w + n, std::memory_order_release);
        return n;
    }

    // Reads up to n samples; returns how many were available.
    std::size_t read(float* out, std::size_t n) noexcept {
        const std::uint64_t r = read_.load(std::memory_order_relaxed);
        const std::uint64_t w = write_.load(std::memory_order_acquire);
        n = std::min(n, static_cast<std::size_t>(w - r));
        copy(out, n, r, /*toRing=*/false);
        read_.store(r + n, std::memory_order_release);
        return n;
    }

    void reset() noexcept {
        read_.store(0, std::memory_order_relaxed);
        write_.store(0, std::memory_order_relaxed);
    }

private:
    void copy(float* p, std::size_t n, std::uint64_t pos, bool toRing) noexcept { copyImpl(p, n, pos, toRing); }
    void copy(const float* p, std::size_t n, std::uint64_t pos, bool toRing) noexcept {
        copyImpl(const_cast<float*>(p), n, pos, toRing);  // read-only when toRing
    }
    void copyImpl(float* p, std::size_t n, std::uint64_t pos, bool toRing) noexcept {
        const std::size_t start = static_cast<std::size_t>(pos % capacity());
        const std::size_t first = std::min(n, capacity() - start);
        if (toRing) {
            std::copy_n(p, first, buffer_.data() + start);
            std::copy_n(p + first, n - first, buffer_.data());
        } else {
            std::copy_n(buffer_.data() + start, first, p);
            std::copy_n(buffer_.data(), n - first, p + first);
        }
    }

    std::vector<float> buffer_;
    std::atomic<std::uint64_t> write_{0};
    std::atomic<std::uint64_t> read_{0};
};

}  // namespace studio::audio
