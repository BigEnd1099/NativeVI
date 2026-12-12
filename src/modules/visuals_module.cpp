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
constexpr uint64_t SET_CAM_FOV              = 0x77262BD6D89991A6ULL;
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
    render::LinearUI* ui) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;
    ui_ = ui;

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

void VisualsModule::on_script_tick(double) {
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
    if (fov_override_) {
        rage::NativeCallContext c{};
        c.push_i32(0);
        c.push_f32(fov_deg_);
        inv_->invoke_guarded(nat::SET_CAM_FOV, c);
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
