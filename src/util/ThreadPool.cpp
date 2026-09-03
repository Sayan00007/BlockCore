// Stub — Phase 5+ implementation
#include "blockcore/util/ThreadPool.hpp"

#include <thread>

namespace blockchain::util {

ThreadPool::ThreadPool(std::size_t num_threads) {
    if (num_threads == 0) {
        num_threads = std::max(1u, std::thread::hardware_concurrency());
    }
    for (std::size_t i = 0; i < num_threads; ++i) {
        workers_.emplace_back([this](std::stop_token st) { workerLoop(st); });
    }
}

ThreadPool::~ThreadPool() { shutdown(); }

auto ThreadPool::workerCount() const noexcept -> std::size_t { return workers_.size(); }

auto ThreadPool::pendingTasks() const noexcept -> std::size_t {
    std::scoped_lock lock(mutex_);
    return tasks_.size();
}

auto ThreadPool::isStopped() const noexcept -> bool {
    std::scoped_lock lock(mutex_);
    return stop_;
}

void ThreadPool::shutdown() {
    {
        std::scoped_lock lock(mutex_);
        if (stop_) return;
        stop_ = true;
    }
    cv_.notify_all();
    for (auto& w : workers_) {
        w.request_stop();
    }
}

void ThreadPool::waitAll() {
    std::unique_lock lock(mutex_);
    cv_.wait(lock, [this] { return tasks_.empty(); });
}

void ThreadPool::workerLoop(std::stop_token stop_token) {
    while (!stop_token.stop_requested()) {
        std::move_only_function<void()> task;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [&] { return stop_ || !tasks_.empty(); });
            if (stop_ && tasks_.empty()) return;
            if (tasks_.empty()) continue;
            task = std::move(tasks_.front());
            tasks_.pop_front();
        }
        if (task) task();
    }
}

}  // namespace blockchain::util
