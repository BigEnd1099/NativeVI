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
#include <atomic>
#include <cstdint>

namespace nvi::modules {

struct PlayerTelemetry {
    rage::Vec3 coords{};
    float heading_rad = 0.0f;
    int32_t health = 0;
    int32_t max_health = 0;
    float total_armour = 0.0f;
    int32_t wanted_level = 0;
    bool noclip_active = false;
};

class PlayerModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        input::InputManager* input,
        render::LinearUI* ui = nullptr);

    void on_script_tick(double dt_seconds);
    void shutdown();

    void trigger_quick_heal();
    void trigger_clear_wanted();
    void trigger_add_cash(int64_t amount, bool pocket_only = false);
    void toggle_noclip();

    [[nodiscard]] PlayerTelemetry telemetry() const noexcept { return tele_; }

private:
    rage::EntityHandle query_player_ped() noexcept;
    rage::EntityHandle query_current_vehicle(rage::EntityHandle ped) noexcept;
    int32_t query_inventory_id(rage::EntityHandle ped) noexcept;
    int64_t read_currency_balance(int32_t inv_id, uint32_t path_hash) noexcept;
    void apply_noclip(double dt, rage::EntityHandle ped);
    void request_model_swap_async(std::string model_name);

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    input::InputManager* input_ = nullptr;
    render::LinearUI* ui_ = nullptr;

    // Persistent user-selected states
    bool god_mode_ = false;
    bool auto_heal_ = false;
    bool auto_armour_ = false;
    bool never_wanted_ = false;
    bool police_ignore_ = false;
    bool everyone_ignore_ = false;
    bool no_ragdoll_ = false;
    bool invisible_ = false;
    bool frozen_ = false;
    bool noclip_ = false;
    float noclip_speed_ = 30.0f;
    bool infinite_stamina_ = false;
    bool seatbelt_ = false;
    bool no_crit_hits_ = false;
    bool never_drown_ = false;
    float run_speed_mult_ = 1.0f;
    int32_t pending_wanted_ = -1;
    int model_idx_ = 0;
    int cash_preset_idx_ = 2;

    int64_t cash_wallet_ = 0;
    int64_t cash_bank_ = 0;
    int64_t cash_stash_ = 0;
    int32_t cash_pocket_ = 0;

    // Dirty flags so we cleanly restore vanilla state when turned OFF or unloaded
    bool dirty_god_ = false;
    bool dirty_never_wanted_ = false;
    bool dirty_police_ignore_ = false;
    bool dirty_everyone_ignore_ = false;
    bool dirty_no_ragdoll_ = false;
    bool dirty_invisible_ = false;
    bool dirty_frozen_ = false;
    bool dirty_noclip_ = false;
    bool dirty_stamina_ = false;
    bool dirty_seatbelt_ = false;
    bool dirty_crit_ = false;
    bool dirty_drown_ = false;
    bool dirty_run_speed_ = false;
    rage::Vec3 noclip_pos_{};
    bool noclip_has_pos_ = false;

    PlayerTelemetry tele_{};
};

} // namespace nvi::modules
