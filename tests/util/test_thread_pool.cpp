#include <gtest/gtest.h>
#include "blockcore/util/ThreadPool.hpp"

#include <atomic>
#include <chrono>
#include <thread>

using namespace blockchain::util;

TEST(ThreadPoolTest, BasicSubmitAndGet) {
    ThreadPool pool(2);
    auto future = pool.submit([]() { return 42; });
    EXPECT_EQ(future.get(), 42);
}

TEST(ThreadPoolTest, ParallelExecution) {
    ThreadPool pool(4);
    std::atomic<int> counter{0};

    std::vector<std::future<void>> futures;
    for (int i = 0; i < 100; ++i) {
        futures.push_back(pool.submit([&counter]() {
            counter.fetch_add(1, std::memory_order_relaxed);
        }));
    }

    for (auto& f : futures) {
        f.get();
    }

    EXPECT_EQ(counter.load(), 100);
}

TEST(ThreadPoolTest, WorkerCount) {
    ThreadPool pool(3);
    EXPECT_EQ(pool.workerCount(), 3u);
}

TEST(ThreadPoolTest, ShutdownRejectsNewTasks) {
    ThreadPool pool(1);
    pool.shutdown();
    EXPECT_TRUE(pool.isStopped());
    EXPECT_THROW(pool.submit([]() {}), std::runtime_error);
}

TEST(ThreadPoolTest, WaitAllDrainsQueue) {
    ThreadPool pool(2);
    std::atomic<int> counter{0};

    for (int i = 0; i < 50; ++i) {
        (void)pool.submit([&counter]() {
            counter.fetch_add(1, std::memory_order_relaxed);
        });
    }

    pool.waitAll();
    // Give workers a moment to finish the last task they dequeued
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_EQ(counter.load(), 50);
}

TEST(ThreadPoolTest, FutureWithException) {
    ThreadPool pool(1);
    auto future = pool.submit([]() -> int {
        throw std::runtime_error("test error");
    });
    EXPECT_THROW(future.get(), std::runtime_error);
}
