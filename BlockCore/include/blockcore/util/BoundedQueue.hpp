#pragma once

// ==============================================================================
// BlockCore — BoundedQueue<T> (Thread-Safe Message Queue)
// ==============================================================================
//
// Bounded, blocking MPSC/MPMC queue for cross-thread communication.
// Used for all inter-thread message passing (Phase 2 manifesto §III).
//
// Properties:
//   - Fixed capacity (backpressure when full)
//   - Blocking push/pop with condition variables
//   - Non-blocking try_push/try_pop variants
//   - Graceful shutdown: unblocks all waiters, drains remaining items
//   - Move-only elements supported
//
// ==============================================================================

#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <optional>
#include <queue>
#include <utility>

namespace blockchain::util {

template <typename T, std::size_t Capacity = 4096>
class BoundedQueue {
public:
    static_assert(Capacity > 0, "BoundedQueue capacity must be > 0");

    BoundedQueue() = default;
    ~BoundedQueue() { shutdown(); }

    // Non-copyable, non-movable
    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;
    BoundedQueue(BoundedQueue&&) = delete;
    BoundedQueue& operator=(BoundedQueue&&) = delete;

    // =========================================================================
    // Blocking Operations
    // =========================================================================

    /// Push an item, blocking if the queue is full
    /// @return false if the queue has been shut down
    auto push(T item) -> bool {
        std::unique_lock lock(mutex_);
        not_full_.wait(lock, [this] {
            return queue_.size() < Capacity || shutdown_;
        });

        if (shutdown_) return false;

        queue_.push(std::move(item));
        lock.unlock();
        not_empty_.notify_one();
        return true;
    }

    /// Pop an item, blocking if the queue is empty
    /// @return std::nullopt if the queue is shut down and empty
    auto pop() -> std::optional<T> {
        std::unique_lock lock(mutex_);
        not_empty_.wait(lock, [this] {
            return !queue_.empty() || shutdown_;
        });

        if (queue_.empty()) return std::nullopt;

        T item = std::move(queue_.front());
        queue_.pop();
        lock.unlock();
        not_full_.notify_one();
        return item;
    }

    // =========================================================================
    // Non-Blocking Operations
    // =========================================================================

    /// Try to push an item without blocking
    /// @return true if the item was pushed, false if full or shut down
    auto tryPush(T item) -> bool {
        std::scoped_lock lock(mutex_);
        if (shutdown_ || queue_.size() >= Capacity) return false;

        queue_.push(std::move(item));
        not_empty_.notify_one();
        return true;
    }

    /// Try to pop an item without blocking
    /// @return The item if available, std::nullopt if empty
    auto tryPop() -> std::optional<T> {
        std::scoped_lock lock(mutex_);
        if (queue_.empty()) return std::nullopt;

        T item = std::move(queue_.front());
        queue_.pop();
        not_full_.notify_one();
        return item;
    }

    // =========================================================================
    // Queue Management
    // =========================================================================

    /// Signal shutdown: unblock all waiting threads, reject new pushes
    void shutdown() {
        {
            std::scoped_lock lock(mutex_);
            shutdown_ = true;
        }
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    /// Check if the queue has been shut down
    [[nodiscard]] auto isShutdown() const noexcept -> bool {
        std::scoped_lock lock(mutex_);
        return shutdown_;
    }

    /// Get the current number of items in the queue
    [[nodiscard]] auto size() const noexcept -> std::size_t {
        std::scoped_lock lock(mutex_);
        return queue_.size();
    }

    /// Check if the queue is empty
    [[nodiscard]] auto empty() const noexcept -> bool {
        std::scoped_lock lock(mutex_);
        return queue_.empty();
    }

    /// Get the maximum capacity
    [[nodiscard]] static constexpr auto capacity() noexcept -> std::size_t {
        return Capacity;
    }

private:
    mutable std::mutex       mutex_;
    std::condition_variable  not_empty_;
    std::condition_variable  not_full_;
    std::queue<T>            queue_;
    bool                     shutdown_{false};
};

}  // namespace blockchain::util
