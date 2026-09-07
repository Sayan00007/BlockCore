// ==============================================================================
// BlockCore — ThreadPool Implementation
// ==============================================================================

#include "blockcore/util/ThreadPool.hpp"

#include <algorithm>

namespace blockchain::util {

ThreadPool::ThreadPool(std::size_t num_threads) {
    if (num_threads == 0) {
        num_threads = std::max(std::size_t{1},
                               static_cast<std::size_t>(std::thread::hardware_concurrency()));
    }

    workers_.reserve(num_threads);
    for (std::size_t i = 0; i < num_threads; ++i) {
        workers_.emplace_back([this](std::stop_token stop_token) {
            workerLoop(std::move(stop_token));
        });
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::workerLoop(std::stop_token stop_token) {
    while (!stop_token.stop_requested()) {
        std::move_only_function<void()> task;

        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this, &stop_token] {
                return !tasks_.empty() || stop_ || stop_token.stop_requested();
            });

            if (tasks_.empty()) {
                if (stop_ || stop_token.stop_requested()) return;
                continue;
            }

            task = std::move(tasks_.front());
            tasks_.pop_front();
        }

        task();
    }
}

void ThreadPool::shutdown() {
    {
        std::scoped_lock lock(mutex_);
        if (stop_) return;
        stop_ = true;
    }
    cv_.notify_all();

    for (auto& worker : workers_) {
        worker.request_stop();
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void ThreadPool::waitAll() {
    // Spin-wait until the task queue is empty and all workers are idle
    while (true) {
        {
            std::scoped_lock lock(mutex_);
            if (tasks_.empty()) return;
        }
        std::this_thread::yield();
    }
}

auto ThreadPool::workerCount() const noexcept -> std::size_t {
    return workers_.size();
}

auto ThreadPool::pendingTasks() const noexcept -> std::size_t {
    std::scoped_lock lock(mutex_);
    return tasks_.size();
}

auto ThreadPool::isStopped() const noexcept -> bool {
    std::scoped_lock lock(mutex_);
    return stop_;
}

}  // namespace blockchain::util
