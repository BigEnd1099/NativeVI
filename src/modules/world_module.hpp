// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include <cstdint>
#include <vector>

namespace nvi::modules {

struct WorldTelemetry {
    int32_t hour = 0;
    int32_t minute = 0;
    int32_t second = 0;
    bool clock_paused = false;
    float time_scale = 1.0f;
    float water_offset = 0.0f;
};

class WorldModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online);

    void on_script_tick(double dt_seconds);
    void shutdown();

    [[nodiscard]] WorldTelemetry telemetry() const noexcept { return tele_; }

private:
    void apply_clock_time(int32_t hour, int32_t minute, int32_t second);
    void apply_weather(int idx, float transition_sec);
    void reset_weather();
    void apply_beaufort(int scale);

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;

    int32_t target_hour_ = 12;
    int32_t target_minute_ = 0;
    bool clock_paused_ = false;
    bool sync_windows_time_ = false;
    float time_scale_ = 1.0f;

    int weather_idx_ = 3; // extrasunny
    float weather_blend_sec_ = 4.0f;
    bool weather_frozen_ = false;
    bool auto_weather_cycle_ = false;
    float auto_weather_interval_sec_ = 60.0f;
    double auto_weather_timer_ = 0.0;
    std::vector<int> weather_bag_;

    int ocean_beaufort_ = -1; // -1 = Auto, 0..12
    float water_offset_ = 0.0f;
    float wind_speed_ = -1.0f; // < 0 = Auto
    bool ghost_town_ = false;
    bool city_blackout_ = false;
    float puddle_level_ = -0.1f; // < 0 = Auto
    float ped_density_ = 1.0f;
    float veh_density_ = 1.0f;
    float parked_density_ = 1.0f;
    float traffic_cap_ = 3.0f;
    float clear_radius_ = 100.0f;

    bool dirty_clock_paused_ = false;
    bool dirty_time_scale_ = false;
    bool dirty_weather_ = false;
    bool dirty_beaufort_ = false;
    bool dirty_water_offset_ = false;
    bool dirty_wind_speed_ = false;
    bool dirty_blackout_ = false;
    bool dirty_puddle_ = false;

    WorldTelemetry tele_{};
};

} // namespace nvi::modules
