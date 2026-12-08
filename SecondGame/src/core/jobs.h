#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

// Minimal worker pool for terrain/vegetation generation off the render thread.
class JobPool {
public:
    explicit JobPool(int threads = 0);
    ~JobPool();
    void push(std::function<void()> job);
    // Runs main-thread callbacks queued by jobs (GPU uploads must happen on the GL thread).
    void postMain(std::function<void()> fn);
    void runMain(int maxCount = 1 << 30);
    int pending() const { return pending_.load(); }

private:
    std::vector<std::thread> workers_;
    std::deque<std::function<void()>> jobs_, main_;
    std::mutex m_, mm_;
    std::condition_variable cv_;
    std::atomic<int> pending_{0};
    bool quit_ = false;
};

JobPool& jobs();
