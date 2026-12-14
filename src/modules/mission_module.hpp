// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "input/input_manager.hpp"
#include "render/linear_ui.hpp"
#include <filesystem>
#include <string>

namespace nvi::modules {

class MissionModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        input::InputManager* input,
        render::LinearUI* ui,
        const std::string& host_name,
        const std::string& build_name);

    void on_script_tick(double dt_seconds);
    void shutdown();

    void reveal_full_map();
    void refill_focus();
    void activate_focus();
    bool dump_live_diagnostics(const std::filesystem::path& file_override = {});

    void set_tick_perf_us(double avg_us, double max_us) noexcept {
        tick_avg_us_ = avg_us;
        tick_max_us_ = max_us;
    }

    [[nodiscard]] bool infinite_focus() const noexcept { return infinite_focus_; }
    [[nodiscard]] int relationship_score() const noexcept { return relationship_score_; }
    [[nodiscard]] bool lock_relationship() const noexcept { return lock_relationship_; }
    [[nodiscard]] bool mission_flag() const noexcept { return mission_flag_; }

private:
    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    input::InputManager* input_ = nullptr;
    render::LinearUI* ui_ = nullptr;

    std::string host_name_;
    std::string build_name_;
    double tick_avg_us_ = 0.0;
    double tick_max_us_ = 0.0;

    bool infinite_focus_ = false;
    int relationship_score_ = 50;
    bool lock_relationship_ = false;
    bool mission_flag_ = false;
    bool dirty_rel_ = false;
    bool dirty_mission_flag_ = false;
};

} // namespace nvi::modules
