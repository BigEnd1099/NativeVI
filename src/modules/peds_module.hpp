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
#include <vector>

namespace nvi::modules {

class PedsModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui,
        const data::CatalogLoader* catalogs);

    void spawn_ped_model(uint64_t model_hash, const std::string& label);
    void dismiss_spawned_peds();
    void on_script_tick(double dt_seconds);

private:
    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    const data::CatalogLoader* catalogs_ = nullptr;

    bool spawn_as_bodyguard_ = true;
    bool bodyguard_invincible_ = false;
    std::vector<rage::EntityHandle> spawned_peds_;
    std::vector<uint8_t> valid_mask_; // 0=unchecked, 1=invalid, 2=valid spawnable ped
    size_t validate_cursor_ = 0;
};

} // namespace nvi::modules
