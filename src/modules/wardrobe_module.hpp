// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "render/linear_ui.hpp"
#include <string>
#include <vector>

namespace nvi::modules {

struct SavedOutfitPreset {
    std::string name;
    int32_t preset_idx = 0;
    float dirt = 0.0f;
    float wetness = 0.0f;
};

class WardrobeModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui);

    void on_script_tick(double dt_seconds);
    void shutdown();

    void clean_ped_now();

private:
    void apply_preset_outfit(int32_t idx);
    void capture_snapshot();
    void restore_snapshot();
    void load_presets();
    void save_presets() const;

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;

    bool keep_clean_ = false;
    float dirt_level_ = 0.0f;
    float wetness_level_ = 0.0f;
    int32_t preset_idx_ = 0;
    uint64_t snapshot_collection_ = 0;
    bool dirty_dirt_ = false;
    bool dirty_wet_ = false;
    std::vector<SavedOutfitPreset> presets_;
};

} // namespace nvi::modules
