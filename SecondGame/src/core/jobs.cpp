#include "core/jobs.h"

#include <algorithm>

JobPool::JobPool(int threads) {
    if (threads <= 0) threads = std::max(2, (int)std::thread::hardware_concurrency() - 2);
    for (int t = 0; t < threads; ++t)
        workers_.emplace_back([this] {
            for (;;) {
                std::function<void()> job;
                {
                    std::unique_lock<std::mutex> lk(m_);
                    cv_.wait(lk, [this] { return quit_ || !jobs_.empty(); });
                    if (quit_ && jobs_.empty()) return;
                    job = std::move(jobs_.front());
                    jobs_.pop_front();
                }
                job();
                --pending_;
            }
        });
}

JobPool::~JobPool() {
    {
        std::lock_guard<std::mutex> lk(m_);
        quit_ = true;
        jobs_.clear();
    }
    cv_.notify_all();
    for (auto& w : workers_) w.join();
}

void JobPool::push(std::function<void()> job) {
    ++pending_;
    {
        std::lock_guard<std::mutex> lk(m_);
        jobs_.push_back(std::move(job));
    }
    cv_.notify_one();
}

void JobPool::postMain(std::function<void()> fn) {
    std::lock_guard<std::mutex> lk(mm_);
    main_.push_back(std::move(fn));
}

void JobPool::runMain(int maxCount) {
    for (int k = 0; k < maxCount; ++k) {
        std::function<void()> fn;
        {
            std::lock_guard<std::mutex> lk(mm_);
            if (main_.empty()) return;
            fn = std::move(main_.front());
            main_.pop_front();
        }
        fn();
    }
}

JobPool& jobs() {
    static JobPool pool;
    return pool;
}
