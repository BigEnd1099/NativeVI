// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/world_module.hpp"
#include "common/hash.hpp"
#include "common/logger.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace nvi::modules {

namespace {
// Binary-verified GTA VI 1.0.2.1 hashes
namespace nat {
constexpr uint64_t GET_CLOCK_HOURS                          = 0x3D4E6E6637D30DF7ULL; // ->i32
constexpr uint64_t GET_CLOCK_MINUTES                        = 0x47DC2440B1E9DDCEULL; // ->i32
constexpr uint64_t GET_CLOCK_SECONDS                        = 0x9D4A0F7F49EFE541ULL; // ->i32
constexpr uint64_t SET_CLOCK_TIME                           = 0x04D21127C5AD3A60ULL; // i32,i32,i32,b->
constexpr uint64_t PAUSE_CLOCK                              = 0x6D40C881B2E5A6F3ULL; // b->
constexpr uint64_t SET_TIME_SCALE                           = 0xAF7AB7A9697D509FULL; // f32->
constexpr uint64_t SET_CURR_WEATHER_STATE                   = 0x5E2192A205C1C357ULL; // u32,u32,f32,b->
constexpr uint64_t SET_WEATHER_TYPE                         = 0x01F6A4A5A6E8B0E5ULL; // u32,b,b,b,f32,b,b->
constexpr uint64_t SET_WEATHER_TYPE_FROZEN                  = 0x247EEB5028B53208ULL; // b->
constexpr uint64_t CLEAR_OVERRIDE_WEATHER                   = 0x9001C33C7F5C670EULL; // ->
constexpr uint64_t CLEAR_WEATHER_TYPE_PERSIST               = 0xECE1B51627A201A3ULL; // ->
constexpr uint64_t FORCE_LIGHTNING_FLASH                    = 0xAEF05F7FC9624A4DULL; // ->
constexpr uint64_t OVERRIDE_OCEAN_BEAUFORT_SCALE            = 0x077EC09603F21411ULL; // i32,b->
constexpr uint64_t SET_PED_DENSITY_MULTIPLIER_THIS_FRAME    = 0x20E10293D13ADD21ULL; // f32->
constexpr uint64_t SET_VEHICLE_DENSITY_MULTIPLIER_FRAME     = 0x03D84ECC9F9C8B14ULL; // f32->
constexpr uint64_t SET_RANDOM_VEHICLE_DENSITY_FRAME         = 0x6F1E15F3E06E2BBBULL; // f32->
constexpr uint64_t SET_PARKED_VEHICLE_DENSITY_FRAME         = 0xC729E2B501205689ULL; // f32->
constexpr uint64_t SET_VEHICLE_DENSITY_CAP                  = 0x5500241FDEFFE663ULL; // f32->
constexpr uint64_t CLEAR_AREA                               = 0x15882A4EC477D569ULL; // v3,f32,u64->
constexpr uint64_t CLEAR_AREA_OF_PEDS                       = 0x13EF4B1E67AE2185ULL; // v3,f32,i32->
constexpr uint64_t SET_GLOBAL_WATER_HEIGHT_OFFSET           = 0x0E6AB09603F21411ULL; // f32->
constexpr uint64_t SET_WIND_SPEED                           = 0x23FB56602FF3D27DULL; // f32->
constexpr uint64_t REMOVE_WETNESS                           = 0x35DECF1A3B15507BULL; // v3,f32->
constexpr uint64_t DISABLE_LODLIGHTS                        = 0x953D811632D7B1D0ULL; // b->
constexpr uint64_t SET_PUDDLE_LEVEL_OVERRIDE                = 0x6A9F030D8D984D25ULL; // f32->
constexpr uint64_t CLEAR_PUDDLE_LEVEL_OVERRIDE              = 0x3A56D3FE817FF82FULL; // ->
constexpr uint64_t SET_MINIMAP_HIDE_FOW                     = 0x1B95E258670B3C14ULL; // b->
constexpr uint64_t PLAYER_PED_ID                            = 0x6471F11FF69D8A77ULL; // ->h
constexpr uint64_t GET_ENTITY_COORDS                        = 0x6C660BB25792A0F9ULL; // h,b->v3
} // namespace nat

struct WeatherDef {
    const char* key;
    const char* label;
};
constexpr std::array<WeatherDef, 19> kWeathers{{
    {"sun", "Sun"}, {"sunny", "Sunny"}, {"clear", "Clear"}, {"extrasunny", "Extra Sunny"},
    {"clouds", "Clouds"}, {"cloudy", "Cloudy"}, {"overcast", "Overcast"}, {"drizzle", "Drizzle"},
    {"rain", "Rain"}, {"hail", "Hail"}, {"thunder", "Thunder"}, {"thunderstorm", "Thunderstorm"},
    {"hurricane", "Hurricane"}, {"wind", "Wind"}, {"fog", "Fog"}, {"foggy", "Foggy"},
    {"misty", "Misty"}, {"smog", "Smog"}, {"snow", "Snow"}
}};

constexpr std::array<const char*, 14> kBeaufortLabels{{
    "Auto", "0 Glassy Calm", "1 Light Air", "2 Light Breeze", "3 Gentle",
    "4 Moderate", "5 Fresh", "6 Strong", "7 Near Gale", "8 Gale",
    "9 Strong Gale", "10 Storm", "11 Violent", "12 Hurricane"
}};
} // namespace

void WorldModule::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    core::OnlineGuard* online) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;

    reg_->register_page({"world", "root", "menu.world"});

    reg_->register_item({"world.hour", "world", "world.hour", "world.hour_desc",
        FeatureKind::IntSlider, FeatureFlag::None, 0.f, 23.f, 1.f, "%02d h",
        [this]() { return static_cast<float>(tele_.hour); },
        [this](float v) {
            target_hour_ = std::clamp(static_cast<int32_t>(std::lround(v)), 0, 23);
            tele_.hour = target_hour_;
            apply_clock_time(target_hour_, tele_.minute, 0);
        }, {}, {}, ""});

    reg_->register_item({"world.minute", "world", "world.minute", "world.minute_desc",
        FeatureKind::IntSlider, FeatureFlag::None, 0.f, 59.f, 5.f, "%02d m",
        [this]() { return static_cast<float>(tele_.minute); },
        [this](float v) {
            target_minute_ = std::clamp(static_cast<int32_t>(std::lround(v)), 0, 59);
            tele_.minute = target_minute_;
            apply_clock_time(tele_.hour, target_minute_, 0);
        }, {}, {}, ""});

    reg_->register_item({"world.noon", "world", "world.noon", "world.noon_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            target_hour_ = 12; target_minute_ = 0;
            apply_clock_time(12, 0, 0);
        }, {}, ""});

    reg_->register_item({"world.sunset", "world", "world.sunset", "world.sunset_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            target_hour_ = 18; target_minute_ = 30;
            apply_clock_time(18, 30, 0);
        }, {}, ""});

    reg_->register_item({"world.midnight", "world", "world.midnight", "world.midnight_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            target_hour_ = 0; target_minute_ = 0;
            apply_clock_time(0, 0, 0);
        }, {}, ""});

    reg_->register_item({"world.pause_clock", "world", "world.pause_clock", "world.pause_clock_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return clock_paused_ ? 1.f : 0.f; },
        [this](float v) { clock_paused_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"world.sync_system_time", "world", "world.sync_system_time", "world.sync_system_time_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return sync_windows_time_ ? 1.f : 0.f; },
        [this](float v) { sync_windows_time_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"world.time_scale", "world", "world.time_scale", "world.time_scale_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, 0.05f, 1.0f, 0.05f, "%.2fx",
        [this]() { return time_scale_; },
        [this](float v) { time_scale_ = std::clamp(v, 0.05f, 1.0f); }, {}, {}, ""});

    reg_->register_item({"world.weather", "world", "world.weather", "world.weather_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, static_cast<float>(kWeathers.size() - 1), 1.f, "",
        [this]() { return static_cast<float>(weather_idx_); },
        [this](float v) {
            const int n = static_cast<int>(kWeathers.size());
            weather_idx_ = ((static_cast<int>(std::lround(v)) % n) + n) % n;
        },
        {},
        [this]() { return std::string(kWeathers[static_cast<size_t>(weather_idx_)].label); },
        ""});

    reg_->register_item({"world.apply_weather_now", "world", "world.apply_weather_now", "world.apply_weather_now_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) { apply_weather(weather_idx_, 0.0f); }, {}, ""});

    reg_->register_item({"world.transition_weather", "world", "world.transition_weather", "world.transition_weather_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) { apply_weather(weather_idx_, weather_blend_sec_); }, {}, ""});

    reg_->register_item({"world.freeze_weather", "world", "world.freeze_weather", "world.freeze_weather_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return weather_frozen_ ? 1.f : 0.f; },
        [this](float v) { weather_frozen_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"world.auto_weather", "world", "world.auto_weather", "world.auto_weather_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return auto_weather_cycle_ ? 1.f : 0.f; },
        [this](float v) {
            auto_weather_cycle_ = v > 0.5f;
            auto_weather_timer_ = 0.0;
        }, {}, {}, ""});

    reg_->register_item({"world.reset_weather", "world", "world.reset_weather", "world.reset_weather_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) { reset_weather(); }, {}, ""});

    reg_->register_item({"world.lightning", "world", "world.lightning", "world.lightning_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            if (!fibers_) return;
            fibers_->spawn_job("world_lightning", [this]() {
                rage::NativeCallContext ctx{};
                inv_->invoke_guarded(nat::FORCE_LIGHTNING_FLASH, ctx);
            });
        }, {}, ""});

    reg_->register_item({"world.ocean_beaufort", "world", "world.ocean_beaufort", "world.ocean_beaufort_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, -1.f, 12.f, 1.f, "",
        [this]() { return static_cast<float>(ocean_beaufort_); },
        [this](float v) {
            int val = static_cast<int>(std::lround(v));
            if (val > 12) val = -1;
            if (val < -1) val = 12;
            ocean_beaufort_ = val;
            apply_beaufort(ocean_beaufort_);
        },
        {},
        [this]() { return std::string(kBeaufortLabels[static_cast<size_t>(ocean_beaufort_ + 1)]); },
        ""});

    reg_->register_item({"world.ped_density", "world", "world.ped_density", "world.ped_density_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 0.f, 3.f, 0.1f, "%.1fx",
        [this]() { return ped_density_; },
        [this](float v) { ped_density_ = std::clamp(v, 0.f, 3.f); }, {}, {}, ""});

    reg_->register_item({"world.veh_density", "world", "world.veh_density", "world.veh_density_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 0.f, 3.f, 0.1f, "%.1fx",
        [this]() { return veh_density_; },
        [this](float v) { veh_density_ = std::clamp(v, 0.f, 3.f); }, {}, {}, ""});

    reg_->register_item({"world.parked_density", "world", "world.parked_density", "world.parked_density_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 0.f, 3.f, 0.1f, "%.1fx",
        [this]() { return parked_density_; },
        [this](float v) { parked_density_ = std::clamp(v, 0.f, 3.f); }, {}, {}, ""});

    reg_->register_item({"world.clear_area", "world", "world.clear_area", "world.clear_area_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            if (!fibers_) return;
            fibers_->spawn_job("world_clear_area", [this]() {
                rage::NativeCallContext pc{};
                if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
                const auto ped = pc.result_handle();
                if (!ped.valid()) return;
                rage::NativeCallContext gc{};
                gc.push_handle(ped);
                gc.push_bool(true);
                if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
                const auto pos = gc.result_vec3_packed();

                rage::NativeCallContext ca{};
                ca.push_vec3_packed(pos);
                ca.push_f32(clear_radius_);
                ca.push_u64(0);
                inv_->invoke_guarded(nat::CLEAR_AREA, ca);

                rage::NativeCallContext cp{};
                cp.push_vec3_packed(pos);
                cp.push_f32(clear_radius_);
                cp.push_i32(1);
                inv_->invoke_guarded(nat::CLEAR_AREA_OF_PEDS, cp);
            });
        }, {}, ""});

    reg_->register_item({"world.water_offset", "world", "world.water_offset", "world.water_offset_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -30.f, 50.f, 1.f, "%.0f m",
        [this]() { return water_offset_; },
        [this](float v) {
            water_offset_ = std::clamp(v, -30.f, 50.f);
            dirty_water_offset_ = (std::fabs(water_offset_) > 0.01f);
        }, {}, {}, ""});

    reg_->register_item({"world.wind_speed", "world", "world.wind_speed", "world.wind_speed_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -1.f, 12.f, 1.f, "%.0f",
        [this]() { return wind_speed_; },
        [this](float v) {
            wind_speed_ = std::clamp(v, -1.f, 12.f);
            dirty_wind_speed_ = (wind_speed_ >= 0.0f);
        },
        {},
        [this]() -> std::string {
            if (wind_speed_ < 0.0f) return "Auto";
            char b[16]{};
            std::snprintf(b, sizeof(b), "%.0f", wind_speed_);
            return b;
        }, ""});

    reg_->register_item({"world.dry_wetness", "world", "world.dry_wetness", "world.dry_wetness_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            if (!fibers_) return;
            fibers_->spawn_job("world_dry_wetness", [this]() {
                rage::NativeCallContext pc{};
                if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
                const auto ped = pc.result_handle();
                if (!ped.valid()) return;
                rage::NativeCallContext gc{};
                gc.push_handle(ped);
                gc.push_bool(true);
                if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
                rage::NativeCallContext rw{};
                rw.push_vec3_packed(gc.result_vec3_packed());
                rw.push_f32(clear_radius_);
                inv_->invoke_guarded(nat::REMOVE_WETNESS, rw);
            });
        }, {}, ""});

    reg_->register_item({"world.ghost_town", "world", "world.ghost_town", "world.ghost_town_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return ghost_town_ ? 1.f : 0.f; },
        [this](float v) { ghost_town_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"world.traffic_cap", "world", "world.traffic_cap", "world.traffic_cap_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 0.f, 3.f, 0.25f, "%.2fx",
        [this]() { return traffic_cap_; },
        [this](float v) { traffic_cap_ = std::clamp(v, 0.f, 3.f); }, {}, {}, ""});

    reg_->register_item({"world.blackout", "world", "world.blackout", "world.blackout_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return city_blackout_ ? 1.f : 0.f; },
        [this](float v) { city_blackout_ = v > 0.5f; dirty_blackout_ = true; }, {}, {}, ""});

    reg_->register_item({"world.puddle_level", "world", "world.puddle_level", "world.puddle_level_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -0.1f, 1.0f, 0.1f, "%.1f",
        [this]() { return puddle_level_; },
        [this](float v) {
            puddle_level_ = (v < 0.0f) ? -0.1f : std::clamp(v, 0.0f, 1.0f);
            dirty_puddle_ = true;
        },
        {},
        [this]() -> std::string {
            if (puddle_level_ < 0.0f) return "Auto";
            char b[16]{};
            std::snprintf(b, sizeof(b), "%.1f", puddle_level_);
            return b;
        }, ""});

    reg_->register_item({"world.reveal_map", "world", "world.reveal_map", "world.reveal_map_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            if (!fibers_) return;
            fibers_->spawn_job("world_reveal_map", [this]() {
                rage::NativeCallContext mf{};
                mf.push_bool(true);
                inv_->invoke_guarded(nat::SET_MINIMAP_HIDE_FOW, mf);
            });
        }, {}, ""});
}

void WorldModule::apply_clock_time(int32_t hour, int32_t minute, int32_t second) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("world_set_clock", [this, hour, minute, second]() {
        rage::NativeCallContext ctx{};
        ctx.push_i32(hour);
        ctx.push_i32(minute);
        ctx.push_i32(second);
        ctx.push_bool(true);
        inv_->invoke_guarded(nat::SET_CLOCK_TIME, ctx);
    });
}

void WorldModule::apply_weather(int idx, float transition_sec) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    const uint32_t hash = hash::joaat32(kWeathers[static_cast<size_t>(idx)].key);
    fibers_->spawn_job("world_set_weather", [this, hash, transition_sec]() {
        if (transition_sec <= 0.0f) {
            rage::NativeCallContext ctx{};
            ctx.push_u32(hash);
            ctx.push_u32(hash);
            ctx.push_f32(0.0f);
            ctx.push_bool(weather_frozen_);
            inv_->invoke_guarded(nat::SET_CURR_WEATHER_STATE, ctx);
        } else {
            rage::NativeCallContext ctx{};
            ctx.push_u32(hash);
            ctx.push_bool(false);
            ctx.push_bool(weather_frozen_);
            ctx.push_bool(true);
            ctx.push_f32(transition_sec);
            ctx.push_bool(false);
            ctx.push_bool(false);
            inv_->invoke_guarded(nat::SET_WEATHER_TYPE, ctx);
        }
        dirty_weather_ = true;
    });
}

void WorldModule::reset_weather() {
    auto_weather_cycle_ = false;
    weather_frozen_ = false;
    dirty_weather_ = false;
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("world_reset_weather", [this]() {
        rage::NativeCallContext c1{};
        inv_->invoke_guarded(nat::CLEAR_OVERRIDE_WEATHER, c1);
        rage::NativeCallContext c2{};
        inv_->invoke_guarded(nat::CLEAR_WEATHER_TYPE_PERSIST, c2);
        rage::NativeCallContext c3{};
        c3.push_bool(false);
        inv_->invoke_guarded(nat::SET_WEATHER_TYPE_FROZEN, c3);
    });
}

void WorldModule::apply_beaufort(int scale) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    dirty_beaufort_ = (scale >= 0);
    fibers_->spawn_job("world_beaufort", [this, scale]() {
        rage::NativeCallContext ctx{};
        ctx.push_i32(scale);
        ctx.push_bool(scale >= 0);
        inv_->invoke_guarded(nat::OVERRIDE_OCEAN_BEAUFORT_SCALE, ctx);
    });
}

void WorldModule::on_script_tick(double dt_seconds) {
    if (!inv_ || (online_ && online_->is_blocked())) return;

    // Live clock telemetry
    {
        rage::NativeCallContext ch{}, cm{}, cs{};
        if (inv_->invoke_guarded(nat::GET_CLOCK_HOURS, ch)) tele_.hour = ch.result_i32();
        if (inv_->invoke_guarded(nat::GET_CLOCK_MINUTES, cm)) tele_.minute = cm.result_i32();
        if (inv_->invoke_guarded(nat::GET_CLOCK_SECONDS, cs)) tele_.second = cs.result_i32();
    }

    if (sync_windows_time_) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        rage::NativeCallContext ctx{};
        ctx.push_i32(st.wHour);
        ctx.push_i32(st.wMinute);
        ctx.push_i32(st.wSecond);
        ctx.push_bool(false);
        inv_->invoke_guarded(nat::SET_CLOCK_TIME, ctx);
    }

    if (clock_paused_ || dirty_clock_paused_) {
        rage::NativeCallContext pc{};
        pc.push_bool(clock_paused_);
        inv_->invoke_guarded(nat::PAUSE_CLOCK, pc);
        dirty_clock_paused_ = clock_paused_;
        tele_.clock_paused = clock_paused_;
    }

    if (std::fabs(time_scale_ - 1.0f) > 0.001f || dirty_time_scale_) {
        rage::NativeCallContext ts{};
        ts.push_f32(time_scale_);
        inv_->invoke_guarded(nat::SET_TIME_SCALE, ts);
        dirty_time_scale_ = std::fabs(time_scale_ - 1.0f) > 0.001f;
        tele_.time_scale = time_scale_;
    }

    if (auto_weather_cycle_) {
        auto_weather_timer_ += dt_seconds;
        if (auto_weather_timer_ >= static_cast<double>(auto_weather_interval_sec_)) {
            auto_weather_timer_ = 0.0;
            if (weather_bag_.empty()) {
                for (int i = 0; i < static_cast<int>(kWeathers.size()); ++i) {
                    if (i != weather_idx_) weather_bag_.push_back(i);
                }
                std::mt19937 rng(static_cast<uint32_t>(GetTickCount64()));
                std::shuffle(weather_bag_.begin(), weather_bag_.end(), rng);
            }
            weather_idx_ = weather_bag_.back();
            weather_bag_.pop_back();
            apply_weather(weather_idx_, weather_blend_sec_);
        }
    }

    // Per-frame density & world physics multipliers
    const float ped_d = ghost_town_ ? 0.0f : ped_density_;
    const float veh_d = ghost_town_ ? 0.0f : veh_density_;
    const float pk_d  = ghost_town_ ? 0.0f : parked_density_;

    if (ghost_town_ || std::fabs(ped_d - 1.0f) > 0.01f) {
        rage::NativeCallContext pd{};
        pd.push_f32(ped_d);
        inv_->invoke_guarded(nat::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME, pd);
    }
    if (ghost_town_ || std::fabs(veh_d - 1.0f) > 0.01f) {
        rage::NativeCallContext vd{};
        vd.push_f32(veh_d);
        inv_->invoke_guarded(nat::SET_VEHICLE_DENSITY_MULTIPLIER_FRAME, vd);
        rage::NativeCallContext rd{};
        rd.push_f32(veh_d);
        inv_->invoke_guarded(nat::SET_RANDOM_VEHICLE_DENSITY_FRAME, rd);
    }
    if (ghost_town_ || std::fabs(pk_d - 1.0f) > 0.01f) {
        rage::NativeCallContext pk{};
        pk.push_f32(pk_d);
        inv_->invoke_guarded(nat::SET_PARKED_VEHICLE_DENSITY_FRAME, pk);
    }
    if (traffic_cap_ < 2.99f) {
        rage::NativeCallContext tc{};
        tc.push_f32(traffic_cap_);
        inv_->invoke_guarded(nat::SET_VEHICLE_DENSITY_CAP, tc);
    }
    if (dirty_water_offset_ || std::fabs(water_offset_) > 0.01f) {
        rage::NativeCallContext wh{};
        wh.push_f32(water_offset_);
        inv_->invoke_guarded(nat::SET_GLOBAL_WATER_HEIGHT_OFFSET, wh);
        dirty_water_offset_ = std::fabs(water_offset_) > 0.01f;
    }
    tele_.water_offset = water_offset_;

    if (dirty_wind_speed_ || wind_speed_ >= 0.0f) {
        rage::NativeCallContext ws{};
        ws.push_f32(wind_speed_ >= 0.0f ? wind_speed_ : 1.0f);
        inv_->invoke_guarded(nat::SET_WIND_SPEED, ws);
        dirty_wind_speed_ = wind_speed_ >= 0.0f;
    }
    if (dirty_blackout_ || city_blackout_) {
        rage::NativeCallContext bl{};
        bl.push_bool(city_blackout_);
        inv_->invoke_guarded(nat::DISABLE_LODLIGHTS, bl);
        dirty_blackout_ = city_blackout_;
    }
    if (dirty_puddle_) {
        rage::NativeCallContext pd{};
        if (puddle_level_ < 0.0f) {
            inv_->invoke_guarded(nat::CLEAR_PUDDLE_LEVEL_OVERRIDE, pd);
        } else {
            pd.push_f32(puddle_level_);
            inv_->invoke_guarded(nat::SET_PUDDLE_LEVEL_OVERRIDE, pd);
        }
        dirty_puddle_ = false;
    }
}

void WorldModule::shutdown() {
    if (!inv_ || (online_ && online_->is_blocked())) return;
    if (dirty_blackout_) {
        rage::NativeCallContext bl{};
        bl.push_bool(false);
        inv_->invoke_guarded(nat::DISABLE_LODLIGHTS, bl);
    }
    if (puddle_level_ >= 0.0f) {
        rage::NativeCallContext pd{};
        inv_->invoke_guarded(nat::CLEAR_PUDDLE_LEVEL_OVERRIDE, pd);
    }
    if (dirty_clock_paused_) {
        rage::NativeCallContext pc{};
        pc.push_bool(false);
        inv_->invoke_guarded(nat::PAUSE_CLOCK, pc);
    }
    if (dirty_time_scale_) {
        rage::NativeCallContext ts{};
        ts.push_f32(1.0f);
        inv_->invoke_guarded(nat::SET_TIME_SCALE, ts);
    }
    if (dirty_weather_) {
        rage::NativeCallContext c1{};
        inv_->invoke_guarded(nat::CLEAR_OVERRIDE_WEATHER, c1);
        rage::NativeCallContext c2{};
        inv_->invoke_guarded(nat::CLEAR_WEATHER_TYPE_PERSIST, c2);
    }
    if (dirty_beaufort_) {
        rage::NativeCallContext ctx{};
        ctx.push_i32(-1);
        ctx.push_bool(false);
        inv_->invoke_guarded(nat::OVERRIDE_OCEAN_BEAUFORT_SCALE, ctx);
    }
}

} // namespace nvi::modules
