// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "data/catalog_loader.hpp"
#include "input/input_manager.hpp"
#include "render/linear_ui.hpp"
#include <mutex>
#include <string>
#include <vector>

namespace nvi::modules {

struct PlacedProp {
    std::string model;
    uint64_t model_hash = 0;
    rage::EntityHandle handle{};
    rage::Vec3 pos{};
    float pitch_deg = 0.0f;
    float roll_deg = 0.0f;
    float heading_deg = 0.0f;
    bool frozen = true;
    bool collision = true;
};

class CreatorModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        input::InputManager* input,
        render::LinearUI* ui,
        const data::CatalogLoader* catalogs);

    void on_script_tick(double dt_seconds);
    void draw_spooner_inspector(uint32_t screen_w, uint32_t screen_h, float scale);
    void shutdown();

    void toggle_freecam();
    void spawn_prop(uint64_t model_hash, const std::string& model);
    void select_external_entity(rage::EntityHandle handle, const std::string& model_name, rage::Vec3 pos = {});
    void undo_last();
    void clear_all_props();

    [[nodiscard]] bool freecam_active() const noexcept { return freecam_active_; }
    [[nodiscard]] bool cursor_inspector_active() const noexcept { return cursor_inspector_; }
    [[nodiscard]] uint32_t placed_count() const noexcept;

private:
    void nudge_selected(float dx, float dy, float dz, float d_heading_deg);
    void duplicate_selected();
    void delete_selected();
    void save_map(const std::string& name = "autosave");
    void load_map(const std::string& name = "autosave");
    void apply_prop_transform(const PlacedProp& p);

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    input::InputManager* input_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    const data::CatalogLoader* catalogs_ = nullptr;

    bool freecam_active_ = false;
    bool freecam_dirty_ = false;
    bool cursor_inspector_ = false;
    int32_t cam_handle_ = -1;
    rage::Vec3 cam_pos_{};
    float cam_pitch_ = 0.0f;
    float cam_yaw_ = 0.0f;
    float cam_speed_ = 20.0f;
    float cam_fov_ = 55.0f;

    mutable std::mutex props_mu_;
    std::vector<PlacedProp> placed_;
    int selected_idx_ = -1;
    float nudge_step_ = 0.5f;
    char map_name_buf_[64] = "autosave";
};

} // namespace nvi::modules
