// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "data/catalog_loader.hpp"
#include "modules/creator_module.hpp"
#include "render/linear_ui.hpp"
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace nvi::modules {

struct InspectedTarget {
    bool valid = false;
    rage::EntityHandle handle{};
    int32_t entity_type = 0; // 1 = Ped, 2 = Vehicle, 3 = Object
    uint64_t model_hash = 0;
    std::string model_name;
    int32_t health = 0;
    int32_t max_health = 0;
    float distance_m = 0.0f;
    rage::Vec3 coords{};
    bool frozen = false;
};

struct SavedNpcEntry {
    std::string name;
    uint64_t model_hash = 0;
    int32_t health = 200;
};

class InspectorModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui,
        const data::CatalogLoader* catalogs,
        CreatorModule* creator);

    void on_script_tick(double dt_seconds);
    void draw_inspector_hud(uint32_t screen_w, uint32_t screen_h, float scale);
    void shutdown();

    void refresh_raycast();
    void possess_target();
    void clone_target();
    void play_scenario_on_target();
    void toggle_freeze_target(bool freeze);
    void delete_target();
    void send_target_to_spooner();
    bool save_current_target();
    void spawn_saved_npc(size_t idx);
    void clear_saved_npcs();

    void load_saved_npcs(const std::filesystem::path& file_override = {});
    void save_saved_npcs(const std::filesystem::path& file_override = {}) const;

    [[nodiscard]] bool live_hud_active() const noexcept { return live_hud_; }
    [[nodiscard]] InspectedTarget current_target() const;
    [[nodiscard]] std::vector<SavedNpcEntry> saved_npcs() const;

private:
    std::string resolve_model_name(uint64_t h, int32_t entity_type) const;

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    const data::CatalogLoader* catalogs_ = nullptr;
    CreatorModule* creator_ = nullptr;

    bool live_hud_ = false;
    bool locked_ = false;
    int scenario_idx_ = 0;

    mutable std::mutex target_mu_;
    InspectedTarget target_{};
    std::vector<SavedNpcEntry> saved_;
};

} // namespace nvi::modules
