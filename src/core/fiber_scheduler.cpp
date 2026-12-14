// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "core/fiber_scheduler.hpp"
#include "common/logger.hpp"
#include <windows.h>

namespace nvi::core {

namespace {
// 256 KiB committed stack, 512 KiB reserved stack (safe for C++/SEH/native frames)
constexpr SIZE_T kFiberCommitBytes = 256u * 1024u;
constexpr SIZE_T kFiberReserveBytes = 512u * 1024u;
} // namespace

FiberScheduler::~FiberScheduler() {
    shutdown();
}

void FiberScheduler::init_on_script_thread() {
    if (initialized_) return;
    if (IsThreadAFiber()) {
        host_fiber_ = GetCurrentFiber();
        owned_host_fiber_ = false;
        NVI_LOG_INFO("FiberScheduler: host thread is already a fiber (preserving host fiber)");
    } else {
        host_fiber_ = ConvertThreadToFiber(nullptr);
        owned_host_fiber_ = (host_fiber_ != nullptr);
        NVI_LOG_INFO("FiberScheduler: converted script thread to fiber");
    }
    initialized_ = (host_fiber_ != nullptr);
}

void FiberScheduler::spawn_job(std::string name, JobFn fn) {
    if (!fn) return;
    auto job = std::make_unique<Job>();
    job->name = std::move(name);
    job->fn = std::move(fn);
    job->wake_at_ms = 0;

    // Pair (this, job*) via small heap wrapper or store scheduler in TLS
    struct StartPair {
        FiberScheduler* sched;
        Job* job;
    };
    auto* pair = new StartPair{this, job.get()};
    job->fiber = CreateFiberEx(
        kFiberCommitBytes, kFiberReserveBytes, FIBER_FLAG_FLOAT_SWITCH,
        [](LPVOID lp) {
            auto* sp = static_cast<StartPair*>(lp);
            FiberScheduler* sched = sp->sched;
            Job* j = sp->job;
            delete sp;
            if (j && j->fn) {
                j->fn();
            }
            if (j) j->finished = true;
            if (sched && sched->host_fiber_) {
                SwitchToFiber(sched->host_fiber_);
            }
        },
        pair);

    if (!job->fiber) {
        delete pair;
        NVI_LOG_ERROR("FiberScheduler: CreateFiberEx failed for '%s'", job->name.c_str());
        return;
    }

    std::lock_guard lock(mu_);
    jobs_.push_back(std::move(job));
}

void FiberScheduler::yield_ms(uint32_t ms) {
    if (!current_job_ || !host_fiber_) return;
    current_job_->wake_at_ms = GetTickCount64() + ms;
    SwitchToFiber(host_fiber_);
}

void FiberScheduler::tick(double) {
    if (!initialized_) {
        init_on_script_thread();
    }
    if (!host_fiber_) return;

    const uint64_t now = GetTickCount64();
    std::vector<Job*> runnable;
    {
        std::lock_guard lock(mu_);
        for (auto& j : jobs_) {
            if (!j->finished && now >= j->wake_at_ms) {
                runnable.push_back(j.get());
            }
        }
    }

    for (Job* j : runnable) {
        current_job_ = j;
        SwitchToFiber(j->fiber);
        current_job_ = nullptr;
    }

    std::lock_guard lock(mu_);
    for (auto it = jobs_.begin(); it != jobs_.end();) {
        if ((*it)->finished) {
            if ((*it)->fiber) {
                DeleteFiber((*it)->fiber);
            }
            it = jobs_.erase(it);
        } else {
            ++it;
        }
    }
}

void FiberScheduler::shutdown() {
    {
        std::lock_guard lock(mu_);
        for (auto& j : jobs_) {
            if (j->fiber) {
                DeleteFiber(j->fiber);
                j->fiber = nullptr;
            }
        }
        jobs_.clear();
    }
    if (owned_host_fiber_ && IsThreadAFiber()) {
        ConvertFiberToThread();
    }
    host_fiber_ = nullptr;
    owned_host_fiber_ = false;
    initialized_ = false;
}

size_t FiberScheduler::active_job_count() const {
    std::lock_guard lock(mu_);
    return jobs_.size();
}

} // namespace nvi::core
