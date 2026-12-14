// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace nvi::core {

class FiberScheduler {
public:
    using JobFn = std::function<void()>;

    ~FiberScheduler();

    // Must be called from the script thread. Checks IsThreadAFiber() before ConvertThreadToFiber.
    void init_on_script_thread();
    void tick(double dt_seconds);
    void shutdown();

    void spawn_job(std::string name, JobFn fn);
    void yield_ms(uint32_t ms);

    [[nodiscard]] size_t active_job_count() const;
    [[nodiscard]] bool host_was_already_fiber() const noexcept { return !owned_host_fiber_; }

private:
    struct Job {
        std::string name;
        JobFn fn;
        void* fiber = nullptr;
        uint64_t wake_at_ms = 0;
        bool finished = false;
    };

    static void __stdcall fiber_entry(void* param);

    void* host_fiber_ = nullptr;
    bool owned_host_fiber_ = false;
    bool initialized_ = false;
    Job* current_job_ = nullptr;
    mutable std::mutex mu_;
    std::vector<std::unique_ptr<Job>> jobs_;
};

} // namespace nvi::core
