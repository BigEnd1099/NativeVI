// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/inspector_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include "render/theme.hpp"
#ifndef NVI_HEADLESS_TESTS
#include <imgui.h>
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t DOES_ENTITY_EXIST        = 0xD1F0E9882BD42914ULL;
constexpr uint64_t GET_ENTITY_TYPE          = 0x5B994B1F68096953ULL;
constexpr uint64_t GET_ENTITY_MODEL         = 0x6DEF2C9A2589560CULL;
constexpr uint64_t GET_ENTITY_HEALTH        = 0x158C3F087DC97878ULL;
constexpr uint64_t GET_ENTITY_MAX_HEALTH    = 0x92E8F3C3EA28A89FULL;
constexpr uint64_t GET_ENTITY_COORDS        = 0x6C660BB25792A0F9ULL;
constexpr uint64_t FREEZE_ENTITY_POSITION   = 0x294E68AB82610485ULL;
constexpr uint64_t DELETE_ENTITY            = 0x42E65B68B32C7387ULL;
constexpr uint64_t GET_GAMEPLAY_CAM_COORD   = 0xF467A691A6ACDFDFULL;
constexpr uint64_t GET_GAMEPLAY_CAM_ROT     = 0xA7D6A859FDAD2D4AULL;
constexpr uint64_t START_SHAPE_TEST_LOS     = 0x5CE1AA79C886F927ULL;
constexpr uint64_t GET_SHAPE_TEST_RESULT    = 0xAEF704E212175383ULL;
constexpr uint64_t CHANGE_PLAYER_PED        = 0xF4F8302A9720DDC6ULL;
constexpr uint64_t CLONE_PED_ASYNC          = 0x8028290CFD9E5C58ULL;
constexpr uint64_t TASK_START_SCENARIO_2    = 0xD3102DEA56E81C60ULL;
} // namespace nat

constexpr size_t kMaxSavedNpcs = 20;

constexpr std::array<const char*, 8> kDefaultScenarios{{
    "WORLD_HUMAN_STAND_IMPATIENT",
    "WORLD_HUMAN_SMOKING",
    "WORLD_HUMAN_DRINKING",
    "WORLD_HUMAN_CLIPBOARD",
    "WORLD_HUMAN_GUARD_STAND",
    "WORLD_HUMAN_PAPARAZZI",
    "WORLD_HUMAN_YOGA",
    "WORLD_HUMAN_SUNBATHE"
}};

const char* entity_type_label(int32_t t) noexcept {
    switch (t) {
        case 1: return "PED";
        case 2: return "VEHICLE";
        case 3: return "OBJECT";
        default: return "ENTITY";
    }
}

rage::Vec3 cam_forward(rage::Vec3 rot_rad) noexcept {
    const float cp = std::cos(rot_rad.x);
    return rage::Vec3{
        -std::sin(rot_rad.z) * cp,
         std::cos(rot_rad.z) * cp,
         std::sin(rot_rad.x)
    };
}
} // namespace

void InspectorModule::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    core::OnlineGuard* online,
    render::LinearUI* ui,
    const data::CatalogLoader* catalogs,
    CreatorModule* creator) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;
    ui_ = ui;
    catalogs_ = catalogs;
    creator_ = creator;

    load_saved_npcs();

    reg_->register_page({"inspector", "root", "menu.inspector"});
    reg_->register_page({"inspector_saved", "inspector", "inspector.saved_sub"});

    reg_->register_item({"inspector.live_hud", "inspector", "inspector.live_hud", "inspector.live_hud_desc",
        FeatureKind::Toggle, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "",
        [this]() { return live_hud_ ? 1.f : 0.f; },
        [this](float v) {
            live_hud_ = v > 0.5f;
            if (live_hud_) refresh_raycast();
        }, {}, {}, ""});

    reg_->register_item({"inspector.lock_target", "inspector", "inspector.lock_target", "inspector.lock_target_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return locked_ ? 1.f : 0.f; },
        [this](float v) { locked_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"inspector.target_info", "inspector", "inspector.target_info", "inspector.target_info_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "", {}, {}, {},
        [this]() -> std::string {
            const auto t = current_target();
            if (!t.valid) return "None";
            char b[64]{};
            std::snprintf(b, sizeof(b), "%s (%.1fm)", t.model_name.c_str(), t.distance_m);
            return b;
        }, ""});

    reg_->register_item({"inspector.possess", "inspector", "inspector.possess", "inspector.possess_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { possess_target(); }, {}, ""});

    reg_->register_item({"inspector.clone", "inspector", "inspector.clone", "inspector.clone_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { clone_target(); }, {}, ""});

    reg_->register_item({"inspector.scenario_preset", "inspector", "inspector.scenario_preset", "inspector.scenario_preset_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 50.f, 1.f, "",
        [this]() { return static_cast<float>(scenario_idx_); },
        [this](float v) {
            const int n = (catalogs_ && !catalogs_->scenarios().empty())
                ? static_cast<int>(std::min<size_t>(catalogs_->scenarios().size(), 40))
                : static_cast<int>(kDefaultScenarios.size());
            const int r = static_cast<int>(std::lround(v)) % std::max(1, n);
            scenario_idx_ = r < 0 ? r + n : r;
        },
        {},
        [this]() -> std::string {
            if (catalogs_ && !catalogs_->scenarios().empty()) {
                const size_t idx = static_cast<size_t>(scenario_idx_) % catalogs_->scenarios().size();
                return catalogs_->scenarios()[idx].label;
            }
            return kDefaultScenarios[static_cast<size_t>(scenario_idx_) % kDefaultScenarios.size()];
        }, ""});

    reg_->register_item({"inspector.play_scenario", "inspector", "inspector.play_scenario", "inspector.play_scenario_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { play_scenario_on_target(); }, {}, ""});

    reg_->register_item({"inspector.freeze", "inspector", "inspector.freeze", "inspector.freeze_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() {
            const auto t = current_target();
            return t.frozen ? 1.f : 0.f;
        },
        [this](float v) { toggle_freeze_target(v > 0.5f); }, {}, {}, ""});

    reg_->register_item({"inspector.delete", "inspector", "inspector.delete", "inspector.delete_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { delete_target(); }, {}, ""});

    reg_->register_item({"inspector.send_spooner", "inspector", "inspector.send_spooner", "inspector.send_spooner_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { send_target_to_spooner(); }, {}, ""});

    reg_->register_item({"inspector.save_npc", "inspector", "inspector.save_npc", "inspector.save_npc_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { save_current_target(); }, {}, ""});

    reg_->register_item({"inspector.saved_sub", "inspector", "inspector.saved_sub", "inspector.saved_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "inspector_saved"});

    reg_->register_item({"inspector.clear_saved", "inspector_saved", "inspector.clear_saved", "inspector.clear_saved_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { clear_saved_npcs(); }, {}, ""});

    reg_->register_dynamic_page("inspector_saved", [this]() -> std::vector<FeatureItem> {
        std::vector<FeatureItem> out;
        std::vector<SavedNpcEntry> copy = saved_npcs();
        for (size_t i = 0; i < copy.size(); ++i) {
            FeatureItem it;
            it.id = "inspector.saved_" + std::to_string(i);
            it.page_id = "inspector_saved";
            it.label_key = copy[i].name;
            it.desc_key = "inspector.spawn_saved_desc";
            it.kind = FeatureKind::Action;
            it.action = [this, i](uint64_t) { spawn_saved_npc(i); };
            it.dynamic_label = [hp = copy[i].health]() { return "HP " + std::to_string(hp); };
            out.push_back(std::move(it));
        }
        return out;
    });
}

std::string InspectorModule::resolve_model_name(uint64_t h, int32_t entity_type) const {
    if (catalogs_) {
        if (entity_type == 1) {
            for (const auto& p : catalogs_->peds()) {
                if (p.hash == h) return p.model;
            }
        } else if (entity_type == 2) {
            for (const auto& v : catalogs_->vehicles()) {
                if (v.hash == h) return v.model;
            }
        } else if (entity_type == 3) {
            for (const auto& pr : catalogs_->props()) {
                if (pr.hash == h) return pr.model;
            }
        }
    }
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "0x%016llX", static_cast<unsigned long long>(h));
    return buf;
}

void InspectorModule::refresh_raycast() {
    if (!inv_ || (online_ && online_->is_blocked())) return;

    if (inv_->backend() == rage::InvokeBackend::MockPreview) {
        const auto& ms = inv_->mock_state();
        InspectedTarget next;
        next.valid = true;
        next.handle = rage::EntityHandle{0x30000099ULL, 1ULL};
        next.entity_type = 1;
        next.model_hash = hash::murmur3_model64("a_m_y_beach_01");
        next.model_name = "a_m_y_beach_01";
        next.health = 200;
        next.max_health = 200;
        next.distance_m = 12.4f;
        next.coords = rage::Vec3{ms.coords.x + 8.0f, ms.coords.y + 9.4f, ms.coords.z};
        std::lock_guard lock(target_mu_);
        if (locked_ && target_.valid) return;
        next.frozen = target_.frozen;
        target_ = std::move(next);
        return;
    }

    rage::NativeCallContext cc{};
    if (!inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_COORD, cc)) return;
    const rage::Vec3 origin = cc.result_vec3_packed();

    rage::NativeCallContext rc{};
    rc.push_i32(2);
    if (!inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_ROT, rc)) return;
    const rage::Vec3 fwd = cam_forward(rc.result_vec3_packed());
    const rage::Vec3 dest{origin.x + fwd.x * 120.0f, origin.y + fwd.y * 120.0f, origin.z + fwd.z * 120.0f};

    rage::EntityHandle self_ped{};
    {
        rage::NativeCallContext pc{};
        if (inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) self_ped = pc.result_handle();
    }

    rage::NativeCallContext st{};
    st.push_vec3_packed(origin);
    st.push_vec3_packed(dest);
    st.push_i32(-1);
    st.push_handle(self_ped);
    st.push_i32(4);
    if (!inv_->invoke_guarded(nat::START_SHAPE_TEST_LOS, st)) return;
    const int32_t shape_handle = st.result_i32();
    if (shape_handle == 0) return;

    int32_t hit = 0;
    rage::Vec3 end_coords{};
    rage::Vec3 surf_normal{};
    rage::EntityHandle hit_ent{};
    rage::NativeCallContext res{};
    res.push_i32(shape_handle);
    res.push_u64(reinterpret_cast<uint64_t>(&hit));
    res.push_u64(reinterpret_cast<uint64_t>(&end_coords));
    res.push_u64(reinterpret_cast<uint64_t>(&surf_normal));
    res.push_u64(reinterpret_cast<uint64_t>(&hit_ent));
    res.push_bool(false);
    if (!inv_->invoke_guarded(nat::GET_SHAPE_TEST_RESULT, res)) return;

    if (hit == 0 || !hit_ent.valid()) {
        std::lock_guard lock(target_mu_);
        if (!locked_) target_ = {};
        return;
    }

    int32_t etype = 0;
    uint64_t mhash = 0;
    int32_t hp = 0, max_hp = 0;
    rage::Vec3 ent_pos = end_coords;
    {
        rage::NativeCallContext c{}; c.push_handle(hit_ent);
        if (inv_->invoke_guarded(nat::GET_ENTITY_TYPE, c)) etype = c.result_i32();
    }
    {
        rage::NativeCallContext c{}; c.push_handle(hit_ent);
        if (inv_->invoke_guarded(nat::GET_ENTITY_MODEL, c)) mhash = c.result_u32();
    }
    {
        rage::NativeCallContext c{}; c.push_handle(hit_ent);
        if (inv_->invoke_guarded(nat::GET_ENTITY_HEALTH, c)) hp = c.result_i32();
    }
    {
        rage::NativeCallContext c{}; c.push_handle(hit_ent);
        c.push_bool(false);
        if (inv_->invoke_guarded(nat::GET_ENTITY_MAX_HEALTH, c)) max_hp = c.result_i32();
    }
    {
        rage::NativeCallContext c{}; c.push_handle(hit_ent);
        if (inv_->invoke_guarded(nat::GET_ENTITY_COORDS, c)) ent_pos = c.result_vec3_packed();
    }

    const float dx = end_coords.x - origin.x;
    const float dy = end_coords.y - origin.y;
    const float dz = end_coords.z - origin.z;

    InspectedTarget next;
    next.valid = true;
    next.handle = hit_ent;
    next.entity_type = etype;
    next.model_hash = mhash;
    next.model_name = resolve_model_name(mhash, etype);
    next.health = hp;
    next.max_health = max_hp;
    next.distance_m = std::sqrt(dx * dx + dy * dy + dz * dz);
    next.coords = ent_pos;

    std::lock_guard lock(target_mu_);
    if (!locked_) {
        next.frozen = (target_.handle == hit_ent) ? target_.frozen : false;
        target_ = std::move(next);
    }
}

void InspectorModule::on_script_tick(double) {
    if (!live_hud_ || locked_) return;
    refresh_raycast();
}

void InspectorModule::draw_inspector_hud(uint32_t screen_w, uint32_t screen_h, float scale) {
#ifdef NVI_HEADLESS_TESTS
    (void)screen_w;
    (void)screen_h;
    (void)scale;
#else
    if (!live_hud_) return;
    const InspectedTarget t = current_target();
    const float sw = static_cast<float>(screen_w);
    const float sh = static_cast<float>(screen_h);
    const float cx = sw * 0.5f;
    const float cy = sh * 0.5f;
    const float dpi = std::clamp(sh / 1080.0f, 0.92f, 2.0f) * std::clamp(scale, 0.80f, 1.50f);
    const auto& pal = render::ThemeManager::palette();

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImU32 ret_col = t.valid ? pal.accent_primary : pal.text_muted;
    const float arm = 8.0f * dpi;
    const float gap = 3.5f * dpi;
    dl->AddLine(ImVec2(cx - arm, cy), ImVec2(cx - gap, cy), ret_col, 1.5f);
    dl->AddLine(ImVec2(cx + gap, cy), ImVec2(cx + arm, cy), ret_col, 1.5f);
    dl->AddLine(ImVec2(cx, cy - arm), ImVec2(cx, cy - gap), ret_col, 1.5f);
    dl->AddLine(ImVec2(cx, cy + gap), ImVec2(cx, cy + arm), ret_col, 1.5f);
    dl->AddCircleFilled(ImVec2(cx, cy), 1.8f * dpi, ret_col);

    if (!t.valid) return;

    const float cw = 264.0f * dpi;
    const float ch = 84.0f * dpi;
    const float px = cx + 18.0f * dpi;
    const float py = cy - ch * 0.5f;
    dl->AddRectFilled(ImVec2(px, py), ImVec2(px + cw, py + ch), pal.bg_backdrop, 3.0f);
    dl->AddRect(ImVec2(px, py), ImVec2(px + cw, py + ch), pal.border_active, 3.0f, 0, 1.0f);
    dl->AddRectFilled(ImVec2(px, py + 6.0f * dpi), ImVec2(px + 3.0f * dpi, py + ch - 6.0f * dpi), pal.accent_primary, 1.0f);

    char l1[96]{}, l2[96]{}, l3[96]{};
    std::snprintf(l1, sizeof(l1), "%s  %s", entity_type_label(t.entity_type), locked_ ? "[LOCKED]" : "");
    std::snprintf(l2, sizeof(l2), "%s", t.model_name.c_str());
    std::snprintf(l3, sizeof(l3), "HP %d/%d  |  %.1fm%s", t.health, t.max_health, t.distance_m, t.frozen ? "  [FROZEN]" : "");

    ImFont* font = ImGui::GetFont();
    dl->AddText(font, 12.0f * dpi, ImVec2(px + 12.0f * dpi, py + 8.0f * dpi), pal.accent_primary, l1);
    dl->AddText(font, 14.5f * dpi, ImVec2(px + 12.0f * dpi, py + 28.0f * dpi), pal.text_primary, l2);
    dl->AddText(font, 12.5f * dpi, ImVec2(px + 12.0f * dpi, py + 52.0f * dpi), pal.text_secondary, l3);
#endif
}

InspectedTarget InspectorModule::current_target() const {
    std::lock_guard lock(target_mu_);
    return target_;
}

std::vector<SavedNpcEntry> InspectorModule::saved_npcs() const {
    std::lock_guard lock(target_mu_);
    return saved_;
}

void InspectorModule::possess_target() {
    const auto t = current_target();
    if (!t.valid || !fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("insp_possess", [this, t]() {
        rage::NativeCallContext c{};
        c.push_i32(0);
        c.push_handle(t.handle);
        c.push_bool(true);
        c.push_bool(false);
        c.push_bool(false);
        inv_->invoke_guarded(nat::CHANGE_PLAYER_PED, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.inspector"), t.model_name, render::ToastSeverity::Success);
    });
}

void InspectorModule::clone_target() {
    const auto t = current_target();
    if (!t.valid || !fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("insp_clone", [this, t]() {
        rage::NativeCallContext c{};
        c.push_handle(t.handle);
        c.push_bool(true);
        c.push_bool(false);
        c.push_u64(0);
        c.push_bool(false);
        c.push_u64(0);
        c.push_i32(0);
        inv_->invoke_guarded(nat::CLONE_PED_ASYNC, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.inspector"), i18n::tr("inspector.clone"), render::ToastSeverity::Success);
    });
}

void InspectorModule::play_scenario_on_target() {
    const auto t = current_target();
    if (!t.valid || !fibers_ || (online_ && online_->is_blocked())) return;
    std::string scen_name = kDefaultScenarios[static_cast<size_t>(scenario_idx_) % kDefaultScenarios.size()];
    uint32_t sh = hash::joaat32(scen_name);
    if (catalogs_ && !catalogs_->scenarios().empty()) {
        const auto& sc = catalogs_->scenarios()[static_cast<size_t>(scenario_idx_) % catalogs_->scenarios().size()];
        scen_name = sc.label;
        sh = sc.hash;
    }
    fibers_->spawn_job("insp_scenario", [this, t, sh, scen_name]() {
        rage::NativeCallContext c{};
        c.push_handle(t.handle);
        c.push_handle(t.handle);
        c.push_u32(sh);
        c.push_i32(-1);
        c.push_bool(true);
        c.push_f32(1.0f);
        c.push_bool(false);
        inv_->invoke_guarded(nat::TASK_START_SCENARIO_2, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.inspector"), scen_name, render::ToastSeverity::Info);
    });
}

void InspectorModule::toggle_freeze_target(bool freeze) {
    rage::EntityHandle h{};
    {
        std::lock_guard lock(target_mu_);
        if (!target_.valid) return;
        target_.frozen = freeze;
        h = target_.handle;
    }
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("insp_freeze", [this, h, freeze]() {
        rage::NativeCallContext c{};
        c.push_handle(h);
        c.push_bool(freeze);
        inv_->invoke_guarded(nat::FREEZE_ENTITY_POSITION, c);
    });
}

void InspectorModule::delete_target() {
    rage::EntityHandle h{};
    {
        std::lock_guard lock(target_mu_);
        if (!target_.valid) return;
        h = target_.handle;
        target_ = {};
        locked_ = false;
    }
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("insp_del", [this, h]() {
        rage::NativeCallContext c{};
        c.push_handle(h);
        inv_->invoke_guarded(nat::DELETE_ENTITY, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.inspector"), i18n::tr("inspector.delete"), render::ToastSeverity::Info);
    });
}

void InspectorModule::send_target_to_spooner() {
    const auto t = current_target();
    if (!t.valid || !creator_) return;
    creator_->select_external_entity(t.handle, t.model_name, t.coords);
}

bool InspectorModule::save_current_target() {
    const auto t = current_target();
    if (!t.valid) return false;
    {
        std::lock_guard lock(target_mu_);
        if (saved_.size() >= kMaxSavedNpcs) {
            saved_.erase(saved_.begin());
        }
        saved_.push_back(SavedNpcEntry{t.model_name, t.model_hash, t.health});
    }
    save_saved_npcs();
    if (ui_) ui_->push_toast(i18n::tr("inspector.saved_sub"), t.model_name, render::ToastSeverity::Success);
    return true;
}

void InspectorModule::spawn_saved_npc(size_t idx) {
    SavedNpcEntry entry{};
    {
        std::lock_guard lock(target_mu_);
        if (idx >= saved_.size()) return;
        entry = saved_[idx];
    }
    if (!fibers_ || !inv_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("insp_spawn_saved", [this, entry]() {
        rage::Vec3 pos{};
        rage::NativeCallContext cc{};
        if (inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_COORD, cc)) {
            pos = cc.result_vec3_packed();
        }
        pos.x += 2.0f;
        rage::EntityHandle out{};
        inv_->spawn_ped(entry.model_hash, pos, 0.0f, out);
        if (ui_) ui_->push_toast(i18n::tr("inspector.saved_sub"), entry.name, render::ToastSeverity::Success);
    });
}

void InspectorModule::clear_saved_npcs() {
    {
        std::lock_guard lock(target_mu_);
        saved_.clear();
    }
    save_saved_npcs();
}

void InspectorModule::load_saved_npcs(const std::filesystem::path& file_override) {
    const auto p = file_override.empty() ? (paths::user_data_root() / L"saved_npcs.json") : file_override;
    auto doc = json::parse_file(p);
    if (!doc || !doc->is_array()) return;
    std::lock_guard lock(target_mu_);
    saved_.clear();
    for (const auto& el : doc->as_array()) {
        if (!el.is_object()) continue;
        SavedNpcEntry e;
        if (const auto* n = el.find("name")) e.name = n->as_string();
        if (const auto* h = el.find("model_hash")) e.model_hash = h->as_u64(0);
        if (const auto* hp = el.find("health")) e.health = static_cast<int32_t>(hp->as_i64(200));
        if (!e.name.empty() && saved_.size() < kMaxSavedNpcs) saved_.push_back(std::move(e));
    }
}

void InspectorModule::save_saved_npcs(const std::filesystem::path& file_override) const {
    const auto p = file_override.empty() ? (paths::user_data_root() / L"saved_npcs.json") : file_override;
    json::Array arr;
    {
        std::lock_guard lock(target_mu_);
        for (const auto& e : saved_) {
            json::Object o;
            o["name"] = json::Value(e.name);
            o["model_hash"] = json::Value(static_cast<double>(e.model_hash));
            o["health"] = json::Value(static_cast<double>(e.health));
            arr.push_back(json::Value(std::move(o)));
        }
    }
    json::write_file(p, json::Value(std::move(arr)));
}

void InspectorModule::shutdown() {
    live_hud_ = false;
    locked_ = false;
}

} // namespace nvi::modules
