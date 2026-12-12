#pragma once

// Cooperative cancellation for long-running work (import, decode, export...).
// A CancellationSource is owned by whoever may cancel; workers receive a
// CancellationToken and poll it at safe points. Thread-safe.

#include <atomic>
#include <memory>

namespace studio::core {

class CancellationToken {
public:
    // A token that can never be cancelled.
    CancellationToken() = default;

    [[nodiscard]] bool isCancelled() const noexcept {
        return flag_ && flag_->load(std::memory_order_acquire);
    }

private:
    friend class CancellationSource;
    explicit CancellationToken(std::shared_ptr<const std::atomic<bool>> flag) : flag_(std::move(flag)) {}

    std::shared_ptr<const std::atomic<bool>> flag_;
};

class CancellationSource {
public:
    CancellationSource() : flag_(std::make_shared<std::atomic<bool>>(false)) {}

    [[nodiscard]] CancellationToken token() const { return CancellationToken(flag_); }
    void cancel() noexcept { flag_->store(true, std::memory_order_release); }
    [[nodiscard]] bool isCancelled() const noexcept { return flag_->load(std::memory_order_acquire); }

private:
    std::shared_ptr<std::atomic<bool>> flag_;
};

}  // namespace studio::core
