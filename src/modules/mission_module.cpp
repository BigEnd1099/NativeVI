// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/mission_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include "common/paths.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t SET_MINIMAP_HIDE_FOW     = 0x1B95E258670B3C14ULL;
constexpr uint64_t RESET_MINIMAP_FOW        = 0x9388A28D14C34CC7ULL;
constexpr uint64_t SET_SPECIAL_METER        = 0x74C5D2DAF356C98EULL;
constexpr uint64_t SPECIAL_ABILITY_ACTIVATE = 0xD4EA5753445EBFF9ULL;
constexpr uint64_t RESET_SPECIAL_ABILITY    = 0x5C6F8422C801AE63ULL;
constexpr uint64_t SET_PERSCHAR_REL_SCORE   = 0x33D253FD995F1CE2ULL;
constexpr uint64_t SET_MISSION_FLAG         = 0x37A6A63FE57FA549ULL;
} // namespace nat

const char* backend_name(rage::InvokeBackend b) noexcept {
    switch (b) {
        case rage::InvokeBackend::MockPreview:   return "MockPreview";
        case rage::InvokeBackend::ViceHook:      return "ViceHook";
        case rage::InvokeBackend::ViseAbi11:     return "ViseAbi11";
        case rage::InvokeBackend::StandaloneRva: return "StandaloneRva";
        default:                                 return "None";
    }
}
} // namespace

void MissionModule::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    core::OnlineGuard* online,
    input::InputManager* input,
    render::LinearUI* ui,
    const std::string& host_name,
    const std::string& build_name) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;
    input_ = input;
    ui_ = ui;
    host_name_ = host_name;
    build_name_ = build_name;

    reg_->register_page({"mission", "root", "menu.mission"});

    reg_->register_item({"mission.reveal_map", "mission", "mission.reveal_map", "mission.reveal_map_desc",
        FeatureKind::Action, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { reveal_full_map(); }, {}, ""});

    reg_->register_item({"mission.inf_focus", "mission", "mission.inf_focus", "mission.inf_focus_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return infinite_focus_ ? 1.f : 0.f; },
        [this](float v) { infinite_focus_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"mission.refill_focus", "mission", "mission.refill_focus", "mission.refill_focus_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { refill_focus(); }, {}, ""});

    reg_->register_item({"mission.activate_focus", "mission", "mission.activate_focus", "mission.activate_focus_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { activate_focus(); }, {}, ""});

    reg_->register_item({"mission.relationship", "mission", "mission.relationship", "mission.relationship_desc",
        FeatureKind::IntSlider, FeatureFlag::Persistable, -100.f, 100.f, 5.f, "%d",
        [this]() { return static_cast<float>(relationship_score_); },
        [this](float v) {
            relationship_score_ = std::clamp(static_cast<int>(std::lround(v)), -100, 100);
            dirty_rel_ = true;
        }, {}, {}, ""});

    reg_->register_item({"mission.lock_relationship", "mission", "mission.lock_relationship", "mission.lock_relationship_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return lock_relationship_ ? 1.f : 0.f; },
        [this](float v) { lock_relationship_ = v > 0.5f; dirty_rel_ = true; }, {}, {}, ""});

    reg_->register_item({"mission.mission_flag", "mission", "mission.mission_flag", "mission.mission_flag_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return mission_flag_ ? 1.f : 0.f; },
        [this](float v) { mission_flag_ = v > 0.5f; dirty_mission_flag_ = true; }, {}, {}, ""});

    reg_->register_item({"mission.dump_diag", "mission", "mission.dump_diag", "mission.dump_diag_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { dump_live_diagnostics(); }, {}, ""});
}

void MissionModule::reveal_full_map() {
    if (!fibers_ || !inv_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("miss_reveal_map", [this]() {
        rage::NativeCallContext h{};
        h.push_bool(true);
        inv_->invoke_guarded(nat::SET_MINIMAP_HIDE_FOW, h);

        rage::NativeCallContext r{};
        r.push_u32(0);
        inv_->invoke_guarded(nat::RESET_MINIMAP_FOW, r);
        if (ui_) ui_->push_toast(i18n::tr("menu.mission"), i18n::tr("mission.reveal_map"), render::ToastSeverity::Success);
    });
}

void MissionModule::refill_focus() {
    if (!fibers_ || !inv_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("miss_refill_focus", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_i32(0);
        c.push_f32(100.0f);
        inv_->invoke_guarded(nat::SET_SPECIAL_METER, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.mission"), i18n::tr("mission.refill_focus"), render::ToastSeverity::Success);
    });
}

void MissionModule::activate_focus() {
    if (!fibers_ || !inv_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("miss_act_focus", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_i32(0);
        inv_->invoke_guarded(nat::SPECIAL_ABILITY_ACTIVATE, c);
    });
}

bool MissionModule::dump_live_diagnostics(const std::filesystem::path& file_override) {
    const auto p = file_override.empty() ? (paths::user_data_root() / L"logs" / L"nativevi_diag.txt") : file_override;
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;

    const char* layer = input_ ? input_->host_layer_name() : "Unknown";
    const char* back = inv_ ? backend_name(inv_->backend()) : "None";
    const auto quarantined = inv_ ? inv_->quarantined_entries() : std::vector<rage::QuarantineEntry>{};

    f << "NativeVI Live Diagnostics\n";
    f << "=========================\n";
    f << "Host: " << host_name_ << "\n";
    f << "HostLayer: " << layer << "\n";
    f << "Build: " << build_name_ << "\n";
    f << "Backend: " << back << "\n";
    f << "OnlineBlocked: " << ((online_ && online_->is_blocked()) ? "true" : "false") << "\n";
    f << "TickPerfUs: avg=" << tick_avg_us_ << " max=" << tick_max_us_ << "\n";
    f << "QuarantinedNatives: " << quarantined.size() << "\n";
    for (const auto& q : quarantined) {
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), "  - 0x%016llX code=0x%08X addr=0x%llX\n",
                      static_cast<unsigned long long>(q.hash),
                      q.exception_code,
                      static_cast<unsigned long long>(q.fault_addr));
        f << buf;
    }
    f << "InfiniteFocus: " << (infinite_focus_ ? "true" : "false") << "\n";
    f << "RelationshipScore: " << relationship_score_ << (lock_relationship_ ? " (locked)" : "") << "\n";
    f << "MissionFlag: " << (mission_flag_ ? "true" : "false") << "\n";
    f.close();

    if (ui_) ui_->push_toast(i18n::tr("menu.mission"), "nativevi_diag.txt", render::ToastSeverity::Success);
    return true;
}

void MissionModule::on_script_tick(double) {
    if (!inv_ || (online_ && online_->is_blocked())) return;

    if (infinite_focus_) {
        rage::NativeCallContext pc{};
        if (inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) {
            const auto ped = pc.result_handle();
            if (ped.valid()) {
                rage::NativeCallContext c{};
                c.push_handle(ped);
                c.push_i32(0);
                c.push_f32(100.0f);
                inv_->invoke_guarded(nat::SET_SPECIAL_METER, c);
            }
        }
    }

    if (dirty_rel_ || lock_relationship_) {
        rage::NativeCallContext c{};
        c.push_u32(hash::joaat32("player_lucia"));
        c.push_i32(relationship_score_);
        inv_->invoke_guarded(nat::SET_PERSCHAR_REL_SCORE, c);
        dirty_rel_ = lock_relationship_;
    }

    if (dirty_mission_flag_) {
        rage::NativeCallContext c{};
        c.push_bool(mission_flag_);
        inv_->invoke_guarded(nat::SET_MISSION_FLAG, c);
        dirty_mission_flag_ = false;
    }
}

void MissionModule::shutdown() {
    infinite_focus_ = false;
    lock_relationship_ = false;
    if (inv_) {
        rage::NativeCallContext c{};
        inv_->invoke_guarded(nat::RESET_SPECIAL_ABILITY, c);
    }
}

} // namespace nvi::modules
