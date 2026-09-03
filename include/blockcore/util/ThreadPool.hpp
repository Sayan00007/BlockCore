#pragma once

// ==============================================================================
// BlockCore — ThreadPool
// ==============================================================================
//
// Generic worker pool for delegating CPU-bound tasks:
//   - PoW nonce grinding
//   - ECDSA signature verification
//   - Merkle tree computation
//   - Block serialization
//
// Design (Phase 2 manifesto):
//   - std::jthread for auto-joining and cooperative cancellation
//   - std::move_only_function<void()> (C++23) for move-only callables
//   - submit() returns std::future<T> via std::packaged_task
//   - FIFO task queue protected by mutex + condition_variable
//   - Graceful shutdown: drain remaining tasks, then join
//
// ==============================================================================

#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

namespace blockchain::util {

// ==============================================================================
// ThreadPool
// ==============================================================================

class ThreadPool {
public:
    /// Create a thread pool with the given number of worker threads
    /// @param num_threads  Number of workers (default: hardware_concurrency)
    explicit ThreadPool(std::size_t num_threads = 0);

    /// Destructor: signals shutdown and joins all workers
    ~ThreadPool();

    // Non-copyable, non-movable
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;

    // =========================================================================
    // Task Submission
    // =========================================================================

    /// Submit a callable task and get a future for its result
    /// @param task  Any callable (function, lambda, bind expression)
    /// @return std::future<ReturnType> for the task's result
    template <typename F>
        requires std::invocable<F>
    auto submit(F&& task) -> std::future<std::invoke_result_t<F>> {
        using ReturnType = std::invoke_result_t<F>;

        auto packaged = std::packaged_task<ReturnType()>(std::forward<F>(task));
        auto future = packaged.get_future();

        {
            std::scoped_lock lock(mutex_);
            if (stop_) {
                throw std::runtime_error("ThreadPool: cannot submit after shutdown");
            }
            tasks_.emplace_back(
                [pt = std::move(packaged)]() mutable { pt(); }
            );
        }

        cv_.notify_one();
        return future;
    }

    // =========================================================================
    // Pool Management
    // =========================================================================

    /// Get the number of worker threads
    [[nodiscard]] auto workerCount() const noexcept -> std::size_t;

    /// Get the number of pending tasks in the queue
    [[nodiscard]] auto pendingTasks() const noexcept -> std::size_t;

    /// Check if the pool has been shut down
    [[nodiscard]] auto isStopped() const noexcept -> bool;

    /// Manually trigger shutdown (also called by destructor)
    void shutdown();

    /// Wait for all pending tasks to complete (blocks the caller)
    void waitAll();

private:
    /// Worker thread main loop
    void workerLoop(std::stop_token stop_token);

    std::vector<std::jthread>                       workers_;
    std::deque<std::move_only_function<void()>>     tasks_;

    mutable std::mutex      mutex_;
    std::condition_variable  cv_;
    bool                     stop_{false};
};

}  // namespace blockchain::util
