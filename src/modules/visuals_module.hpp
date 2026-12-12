#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "render/linear_ui.hpp"

namespace nvi::modules {

class VisualsModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui);

    void on_script_tick(double dt_seconds);
    void shutdown();

    void clear_timecycle();
    void stop_all_postfx();

    [[nodiscard]] int timecycle_idx() const noexcept { return timecycle_idx_; }
    [[nodiscard]] float timecycle_strength() const noexcept { return timecycle_strength_; }
    [[nodiscard]] bool night_vision() const noexcept { return night_vision_; }
    [[nodiscard]] bool blackout_lights() const noexcept { return blackout_lights_; }
    [[nodiscard]] int radar_zoom() const noexcept { return radar_zoom_; }
    [[nodiscard]] bool fov_override() const noexcept { return fov_override_; }
    [[nodiscard]] float fov_deg() const noexcept { return fov_deg_; }

private:
    void apply_timecycle();
    void apply_postfx();

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;

    int timecycle_idx_ = 0;
    float timecycle_strength_ = 1.0f;
    int postfx_idx_ = 0;
    bool night_vision_ = false;
    bool blackout_lights_ = false;
    int radar_zoom_ = 0;
    bool fov_override_ = false;
    float fov_deg_ = 65.0f;

    bool dirty_night_vision_ = false;
    bool dirty_blackout_ = false;
    bool dirty_radar_zoom_ = false;
};

} // namespace nvi::modules
