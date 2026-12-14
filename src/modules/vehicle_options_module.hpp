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
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace nvi::modules {

struct VehicleTelemetry {
    bool in_vehicle = false;
    float speed_kmh = 0.0f;
    bool speedometer_on = false;
    bool use_mph = false;
};

struct PaintModItem {
    uint32_t item_hash = 0;
    int32_t r = 0;
    int32_t g = 0;
    int32_t b = 0;
};

struct DiscoveredModSlot {
    uint32_t slot_hash = 0;
    int32_t category = -1;
    bool is_paint = false;
    uint32_t orig_item_hash = 0;
    std::string label;
    std::vector<uint32_t> item_hashes;
    std::vector<PaintModItem> paints;
    int selected_index = -1; // -1 = Stock
};

class VehicleOptionsModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        input::InputManager* input,
        render::LinearUI* ui);

    void on_script_tick(double dt_seconds);
    void shutdown();

    void repair_current_vehicle();
    void wash_current_vehicle();
    void flip_current_vehicle();
    void remove_tracker();
    void claim_ownership();

    // Shared cleanroom helpers for VehicleSpawn + VehicleOptions
    static int strip_tracker_only(rage::NativeInvoker* inv, rage::EntityHandle veh) noexcept;
    static void claim_vehicle_ownership(
        rage::NativeInvoker* inv,
        rage::EntityHandle veh,
        rage::EntityHandle ped,
        bool unlock_doors = true) noexcept;
    static int strip_tracker_and_claim(
        rage::NativeInvoker* inv,
        rage::EntityHandle veh,
        rage::EntityHandle ped,
        bool unlock_doors = true) noexcept;

    // Vehicle Customs controls
    void scan_current_vehicle_slots();
    void max_out_performance();
    void reset_all_mods_to_stock();
    void toggle_convertible_roof();
    void request_high_detail_model();
    void apply_paint();
    void restore_original_paint();
    void cycle_vehicle_preset(int dir);
    void refill_nitrous();

    [[nodiscard]] VehicleTelemetry telemetry() const noexcept { return tele_; }
    [[nodiscard]] int engine_stage() const noexcept { return engine_stage_; }
    [[nodiscard]] int brakes_stage() const noexcept { return brakes_stage_; }
    [[nodiscard]] int transmission_stage() const noexcept { return transmission_stage_; }
    [[nodiscard]] int suspension_stage() const noexcept { return suspension_stage_; }
    [[nodiscard]] int armor_stage() const noexcept { return armor_stage_; }
    [[nodiscard]] bool turbo_enabled() const noexcept { return turbo_enabled_; }
    [[nodiscard]] bool nitro_installed() const noexcept { return nitro_installed_; }
    [[nodiscard]] int body_part(size_t idx) const noexcept { return idx < body_parts_.size() ? body_parts_[idx] : 0; }
    [[nodiscard]] int primary_color_idx() const noexcept { return primary_color_idx_; }
    [[nodiscard]] int secondary_color_idx() const noexcept { return secondary_color_idx_; }
    [[nodiscard]] bool extra_enabled(size_t idx) const noexcept { return idx < extras_.size() ? extras_[idx] : false; }
    [[nodiscard]] size_t discovered_slot_count() const noexcept { return discovered_slots_.size(); }

private:
    rage::EntityHandle current_vehicle() noexcept;
    void toggle_door(int32_t door_idx);
    void shut_all_doors();
    void apply_mod_slot_or_perf(uint32_t logical_slot, const char* slot_alias_base, int level_idx);
    void scan_vehicle_sync(rage::EntityHandle veh, bool show_toast);
    void apply_paint_to_vehicle(rage::EntityHandle veh);
    void cycle_discovered_slot(size_t slot_idx, int dir);
    [[nodiscard]] const DiscoveredModSlot* find_discovered_slot(uint32_t logical_slot, const char* slot_alias_base) const noexcept;

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    input::InputManager* input_ = nullptr;
    render::LinearUI* ui_ = nullptr;

    bool veh_god_mode_ = false;
    bool bulletproof_tyres_ = false;
    bool auto_flip_ = false;
    bool infinite_fuel_nitro_ = false;
    bool horn_boost_ = false;
    float horn_boost_speed_ = 55.0f;
    bool siren_active_ = false;
    bool doors_locked_ = false;
    int headlight_mode_ = 0;

    bool dirty_god_ = false;
    bool dirty_tyres_ = false;
    bool dirty_doors_ = false;
    bool dirty_siren_ = false;

    float power_mult_ = 1.0f;
    float top_speed_pct_ = 0.0f;
    bool no_deformation_ = false;
    bool zero_gravity_ = false;
    bool strong_chassis_ = false;
    bool cruise_active_ = false;
    float cruise_target_kmh_ = 90.0f;
    bool speedometer_on_ = true;
    bool use_mph_ = false;
    bool interior_light_ = false;
    bool hazard_lights_ = false;
    bool mute_sirens_ = false;
    bool door_open_[6]{};

    bool dirty_power_ = false;
    bool dirty_top_speed_ = false;
    bool dirty_deform_ = false;
    bool dirty_gravity_ = false;
    bool dirty_strong_ = false;
    bool dirty_hazards_ = false;
    bool dirty_mute_siren_ = false;

    // Granular Vehicle Customs state
    int engine_stage_ = 0;       // 0..4
    int brakes_stage_ = 0;       // 0..3
    int transmission_stage_ = 0; // 0..3
    int suspension_stage_ = 0;   // 0..4
    int armor_stage_ = 0;        // 0..5
    bool turbo_enabled_ = false;
    bool nitro_installed_ = false;
    bool nitro_unlimited_ = false;
    float nitro_capacity_ = 1.0f;

    // Bodywork indices: Spoiler, FrontBumper, RearBumper, Skirts, Exhaust, Grille, Hood, Fenders, Roof, RollCage, Livery
    std::array<int, 11> body_parts_{};

    int primary_color_idx_ = 0;
    int primary_finish_idx_ = 0;
    int secondary_color_idx_ = 0;
    int pearlescent_idx_ = 0;
    bool live_paint_preview_ = true;
    int orig_primary_color_ = 0;
    int orig_secondary_color_ = 0;
    bool orig_paint_captured_ = false;

    int tyre_preset_ = 0;
    bool wheels_can_break_ = true;
    int window_tint_idx_ = 0;
    bool neon_enabled_ = false;
    int neon_color_idx_ = 0;
    int xenon_mode_ = 0;
    int horn_mode_ = 0;
    bool roof_lowered_ = false;
    std::array<bool, 12> extras_{};

    std::vector<DiscoveredModSlot> discovered_slots_;
    std::vector<uint32_t> preset_hashes_;
    int preset_idx_ = -1;
    rage::EntityHandle last_scanned_veh_{};
    rage::EntityHandle auto_scan_requested_veh_{};
    VehicleTelemetry tele_{};
};

} // namespace nvi::modules
