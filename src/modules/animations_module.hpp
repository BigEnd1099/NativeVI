// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "data/catalog_loader.hpp"
#include "render/linear_ui.hpp"
#include <string>

namespace nvi::modules {

class AnimationsModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui,
        const data::CatalogLoader* catalogs);

    void stop_all_tasks();
    void start_scenario_hash(uint32_t hash, const std::string& label);
    void play_player_task(int task_kind, const std::string& label);

private:
    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    const data::CatalogLoader* catalogs_ = nullptr;

    bool loop_scenario_ = true;
};

} // namespace nvi::modules
