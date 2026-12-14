// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/visuals_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t SET_TIMECYCLE_BY_HASH    = 0xDF6B189FEBC2F881ULL;
constexpr uint64_t CLEAR_TIMECYCLE          = 0x29CB6E04F1C0B50DULL;
constexpr uint64_t SET_TIMECYCLE_STRENGTH   = 0x3AB3C0C80248B363ULL;
constexpr uint64_t PLAY_ANIMPOSTFX_HASH     = 0x4750A74C6472A2B3ULL;
constexpr uint64_t ANIMPOSTFX_STOP_ALL      = 0xB39B02DE99A9F5F2ULL;
constexpr uint64_t SET_NIGHTVISION          = 0x2F40D851A5AE175EULL;
constexpr uint64_t DISABLE_FAR_LIGHTS       = 0x953D811632D7B1D0ULL;
constexpr uint64_t SET_RADAR_ZOOM           = 0x43ACC5F135472E82ULL;
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t GET_ENTITY_COORDS        = 0x6C660BB25792A0F9ULL;
constexpr uint64_t GET_ENTITY_HEADING       = 0x91D0AAF83DCF226AULL;
constexpr uint64_t GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FEULL;
constexpr uint64_t CREATE_CAMERA            = 0x15B993B9A8320786ULL;
constexpr uint64_t DESTROY_CAM              = 0x2802AEBAB1981F49ULL;
constexpr uint64_t SET_CAM_COORD            = 0x611B6219061182BEULL;
constexpr uint64_t SET_CAM_ROT              = 0xF52878E69C20597EULL;
constexpr uint64_t SET_CAM_FOV              = 0x77262BD6D89991A6ULL;
constexpr uint64_t POINT_CAM_AT_COORD       = 0xE3C5BF3D6B74C6CBULL;
constexpr uint64_t RENDER_SCRIPT_CAMS       = 0x1B6BD1B0CCD7EE98ULL;
constexpr uint64_t GET_GAMEPLAY_CAM_ROT     = 0xA7D6A859FDAD2D4AULL;
} // namespace nat

struct PresetEntry {
    const char* label;
    const char* token;
};

constexpr std::array<PresetEntry, 11> kTimecycles{{
    {"Default (None)",     ""},
    {"Leonida Golden",     "golden_hour"},
    {"Miami Neon Haze",    "neon_nights"},
    {"Keys Tropical",      "tropical_clear"},
    {"Storm Cinematic",    "storm_cinema"},
    {"35mm Film Noir",     "film_noir"},
    {"Bleach Bypass",      "bleach_bypass"},
    {"Desert Heat",        "heat_haze"},
    {"Underwater Clear",   "underwater_deep"},
    {"Crisp Neutral",      "neutral_studio"},
    {"Vintage Vice 86",    "retro_vice"},
}};

constexpr std::array<PresetEntry, 6> kPostFxPresets{{
    {"None",               ""},
    {"Focus Ramp",         "FocusIn"},
    {"Cinematic Vignette", "CamPushInNeutral"},
    {"Adrenaline Surge",   "BeastLaunch"},
    {"Heat Mirage",        "DrugsTrevorClownsFight"},
    {"Neon Overdrive",     "RaceTurbo"},
}};

int wrap_idx(float v, int n) noexcept {
    if (n <= 0) return 0;
    const int r = static_cast<int>(std::lround(v)) % n;
    return r < 0 ? r + n : r;
}
} // namespace

void VisualsModule::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    core::OnlineGuard* online,
    render::LinearUI* ui,
    input::InputManager* input) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;
    ui_ = ui;
    input_ = input;

    reg_->register_page({"visuals", "root", "menu.visuals"});

    reg_->register_item({"visuals.timecycle", "visuals", "visuals.timecycle", "visuals.timecycle_desc",
        FeatureKind::EnumCycle, FeatureFlag::NewBadge, 0.f, 10.f, 1.f, "",
        [this]() { return static_cast<float>(timecycle_idx_); },
        [this](float v) {
            timecycle_idx_ = wrap_idx(v, static_cast<int>(kTimecycles.size()));
            apply_timecycle();
        },
        {}, [this]() { return std::string(kTimecycles[static_cast<size_t>(timecycle_idx_)].label); }, ""});

    reg_->register_item({"visuals.timecycle_strength", "visuals", "visuals.timecycle_strength", "visuals.timecycle_strength_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 0.0f, 2.0f, 0.05f, "%.2fx",
        [this]() { return timecycle_strength_; },
        [this](float v) {
            timecycle_strength_ = std::clamp(v, 0.0f, 2.0f);
            if (timecycle_idx_ > 0) apply_timecycle();
        }, {}, {}, ""});

    reg_->register_item({"visuals.clear_timecycle", "visuals", "visuals.clear_timecycle", "visuals.clear_timecycle_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { clear_timecycle(); }, {}, ""});

    reg_->register_item({"visuals.postfx", "visuals", "visuals.postfx", "visuals.postfx_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 5.f, 1.f, "",
        [this]() { return static_cast<float>(postfx_idx_); },
        [this](float v) {
            postfx_idx_ = wrap_idx(v, static_cast<int>(kPostFxPresets.size()));
            apply_postfx();
        },
        {}, [this]() { return std::string(kPostFxPresets[static_cast<size_t>(postfx_idx_)].label); }, ""});

    reg_->register_item({"visuals.stop_postfx", "visuals", "visuals.stop_postfx", "visuals.stop_postfx_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { stop_all_postfx(); }, {}, ""});

    reg_->register_item({"visuals.night_vision", "visuals", "visuals.night_vision", "visuals.night_vision_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return night_vision_ ? 1.f : 0.f; },
        [this](float v) { night_vision_ = v > 0.5f; dirty_night_vision_ = true; }, {}, {}, ""});

    reg_->register_item({"visuals.blackout_lights", "visuals", "visuals.blackout_lights", "visuals.blackout_lights_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return blackout_lights_ ? 1.f : 0.f; },
        [this](float v) { blackout_lights_ = v > 0.5f; dirty_blackout_ = true; }, {}, {}, ""});

    reg_->register_item({"visuals.clean_record", "visuals", "visuals.clean_record", "visuals.clean_record_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return (ui_ && ui_->is_clean_record()) ? 1.f : 0.f; },
        [this](float v) { if (ui_) ui_->set_clean_record_mode(v > 0.5f); }, {}, {}, ""});

    reg_->register_item({"visuals.radar_zoom", "visuals", "visuals.radar_zoom", "visuals.radar_zoom_desc",
        FeatureKind::IntSlider, FeatureFlag::Persistable, 0.f, 1400.f, 50.f, "%d",
        [this]() { return static_cast<float>(radar_zoom_); },
        [this](float v) {
            radar_zoom_ = std::clamp(static_cast<int>(std::lround(v)), 0, 1400);
            dirty_radar_zoom_ = true;
        }, {}, {}, ""});

    reg_->register_item({"visuals.fov_override", "visuals", "visuals.fov_override", "visuals.fov_override_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return fov_override_ ? 1.f : 0.f; },
        [this](float v) { fov_override_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"visuals.fov_deg", "visuals", "visuals.fov_deg", "visuals.fov_deg_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 30.f, 110.f, 2.5f, "%.0f deg",
        [this]() { return fov_deg_; },
        [this](float v) { fov_deg_ = std::clamp(v, 30.f, 110.f); }, {}, {}, ""});
}

void VisualsModule::apply_timecycle() {
    if (!fibers_ || !inv_ || (online_ && online_->is_blocked())) return;
    const int idx = timecycle_idx_;
    const float str = timecycle_strength_;
    fibers_->spawn_job("vis_timecycle", [this, idx, str]() {
        if (idx <= 0) {
            rage::NativeCallContext c{};
            inv_->invoke_guarded(nat::CLEAR_TIMECYCLE, c);
            return;
        }
        const uint32_t h = hash::joaat32(kTimecycles[static_cast<size_t>(idx)].token);
        rage::NativeCallContext tc{};
        tc.push_u32(h);
        inv_->invoke_guarded(nat::SET_TIMECYCLE_BY_HASH, tc);
        rage::NativeCallContext st{};
        st.push_f32(str);
        inv_->invoke_guarded(nat::SET_TIMECYCLE_STRENGTH, st);
    });
}

void VisualsModule::clear_timecycle() {
    timecycle_idx_ = 0;
    if (!fibers_ || !inv_) return;
    fibers_->spawn_job("vis_clear_tc", [this]() {
        rage::NativeCallContext c{};
        inv_->invoke_guarded(nat::CLEAR_TIMECYCLE, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.visuals"), i18n::tr("visuals.clear_timecycle"), render::ToastSeverity::Info);
    });
}

void VisualsModule::apply_postfx() {
    if (!fibers_ || !inv_ || (online_ && online_->is_blocked())) return;
    const int idx = postfx_idx_;
    fibers_->spawn_job("vis_postfx", [this, idx]() {
        rage::NativeCallContext stop{};
        inv_->invoke_guarded(nat::ANIMPOSTFX_STOP_ALL, stop);
        if (idx <= 0) return;
        const uint32_t h = hash::joaat32(kPostFxPresets[static_cast<size_t>(idx)].token);
        rage::NativeCallContext play{};
        play.push_u32(h);
        inv_->invoke_guarded(nat::PLAY_ANIMPOSTFX_HASH, play);
    });
}

void VisualsModule::stop_all_postfx() {
    postfx_idx_ = 0;
    if (!fibers_ || !inv_) return;
    fibers_->spawn_job("vis_stop_pfx", [this]() {
        rage::NativeCallContext stop{};
        inv_->invoke_guarded(nat::ANIMPOSTFX_STOP_ALL, stop);
    });
}

void VisualsModule::on_script_tick(double dt_seconds) {
    if (!inv_ || (online_ && online_->is_blocked())) return;

    if (dirty_night_vision_ || night_vision_) {
        rage::NativeCallContext c{};
        c.push_bool(night_vision_);
        inv_->invoke_guarded(nat::SET_NIGHTVISION, c);
        dirty_night_vision_ = night_vision_;
    }
    if (dirty_blackout_ || blackout_lights_) {
        rage::NativeCallContext c{};
        c.push_bool(blackout_lights_);
        inv_->invoke_guarded(nat::DISABLE_FAR_LIGHTS, c);
        dirty_blackout_ = blackout_lights_;
    }
    if (dirty_radar_zoom_ || radar_zoom_ > 0) {
        rage::NativeCallContext c{};
        c.push_i32(radar_zoom_);
        inv_->invoke_guarded(nat::SET_RADAR_ZOOM, c);
        dirty_radar_zoom_ = false;
    }

    // Scripted follow-cam FOV override (1.0.2.1 SET_CAM_FOV only operates on script camera handles)
    if (fov_override_) {
        if (fov_cam_handle_ < 0 && inv_->backend() != rage::InvokeBackend::MockPreview) {
            rage::NativeCallContext cc{};
            cc.push_u32(hash::joaat32("DEFAULT_SCRIPTED_CAMERA"));
            cc.push_bool(true);
            if (inv_->invoke_guarded(nat::CREATE_CAMERA, cc)) {
                fov_cam_handle_ = cc.result_i32();
            }
            rage::NativeCallContext gr{};
            gr.push_i32(2);
            if (inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_ROT, gr)) {
                const auto rot = gr.result_vec3_packed();
                fov_cam_pitch_ = rot.x;
                fov_cam_yaw_ = rot.z;
            }
            rage::NativeCallContext rc{};
            rc.push_bool(true);
            rc.push_bool(false);
            rc.push_i32(0);
            rc.push_bool(true);
            rc.push_bool(false);
            rc.push_i32(0);
            inv_->invoke_guarded(nat::RENDER_SCRIPT_CAMS, rc);
        }

        if (fov_cam_handle_ >= 0) {
            bool manual_orbit = false;
            if (input_) {
                const auto gp = input_->gamepad();
                const float dt = static_cast<float>(std::clamp(dt_seconds, 0.001, 0.1));
                if (gp.connected && (std::fabs(gp.rx) > 0.08f || std::fabs(gp.ry) > 0.08f)) {
                    fov_cam_yaw_ -= gp.rx * 2.2f * dt;
                    fov_cam_pitch_ = std::clamp(fov_cam_pitch_ + gp.ry * 1.4f * dt, -0.9f, 0.8f);
                    manual_orbit = true;
                }
            }

            rage::NativeCallContext pc{};
            if (inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) {
                const auto ped = pc.result_handle();
                if (ped.valid()) {
                    if (!manual_orbit) {
                        rage::NativeCallContext hc{};
                        hc.push_handle(ped);
                        if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, hc)) {
                            const float target_yaw = hc.result_f32();
                            float diff = target_yaw - fov_cam_yaw_;
                            while (diff > 3.1415926f) diff -= 6.2831853f;
                            while (diff < -3.1415926f) diff += 6.2831853f;
                            fov_cam_yaw_ += diff * std::clamp(static_cast<float>(dt_seconds) * 5.0f, 0.05f, 0.5f);
                        }
                    }
                    rage::NativeCallContext gc{};
                    gc.push_handle(ped);
                    gc.push_bool(true);
                    if (inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) {
                        const auto ppos = gc.result_vec3_packed();
                        bool in_veh = false;
                        rage::NativeCallContext vc{};
                        vc.push_handle(ped);
                        vc.push_bool(false);
                        if (inv_->invoke_guarded(nat::GET_VEHICLE_PED_IS_USING, vc)) {
                            in_veh = vc.result_handle().valid();
                        }
                        const float dist = in_veh ? 5.2f : 3.2f;
                        const float ch = std::cos(fov_cam_pitch_);
                        const rage::Vec3 cam_pos{
                            ppos.x + std::sin(fov_cam_yaw_) * dist * ch,
                            ppos.y - std::cos(fov_cam_yaw_) * dist * ch,
                            ppos.z + (in_veh ? 1.45f : 1.05f) - std::sin(fov_cam_pitch_) * dist * 0.65f
                        };
                        rage::NativeCallContext sc{};
                        sc.push_i32(fov_cam_handle_);
                        sc.push_vec3_packed(cam_pos);
                        sc.push_bool(true);
                        inv_->invoke_guarded(nat::SET_CAM_COORD, sc);

                        rage::NativeCallContext ptc{};
                        ptc.push_i32(fov_cam_handle_);
                        ptc.push_vec3_packed(rage::Vec3{ppos.x, ppos.y, ppos.z + (in_veh ? 0.65f : 0.60f)});
                        inv_->invoke_guarded(nat::POINT_CAM_AT_COORD, ptc);
                    }
                }
            }
            rage::NativeCallContext sf{};
            sf.push_i32(fov_cam_handle_);
            sf.push_f32(fov_deg_);
            inv_->invoke_guarded(nat::SET_CAM_FOV, sf);
        } else {
            rage::NativeCallContext c{};
            c.push_i32(0);
            c.push_f32(fov_deg_);
            inv_->invoke_guarded(nat::SET_CAM_FOV, c);
        }
    } else if (fov_cam_handle_ >= 0) {
        rage::NativeCallContext rc{};
        rc.push_bool(false);
        rc.push_bool(false);
        rc.push_i32(0);
        rc.push_bool(true);
        rc.push_bool(false);
        rc.push_i32(0);
        inv_->invoke_guarded(nat::RENDER_SCRIPT_CAMS, rc);

        rage::NativeCallContext dc{};
        dc.push_i32(fov_cam_handle_);
        dc.push_bool(false);
        inv_->invoke_guarded(nat::DESTROY_CAM, dc);
        fov_cam_handle_ = -1;
    }
}

void VisualsModule::shutdown() {
    night_vision_ = false;
    blackout_lights_ = false;
    fov_override_ = false;
    radar_zoom_ = 0;
    if (inv_) {
        rage::NativeCallContext c{};
        inv_->invoke_guarded(nat::CLEAR_TIMECYCLE, c);
        inv_->invoke_guarded(nat::ANIMPOSTFX_STOP_ALL, c);
    }
    on_script_tick(0.0);
}

} // namespace nvi::modules
