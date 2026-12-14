// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/animations_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include <array>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID                  = 0x6471F11FF69D8A77ULL;
constexpr uint64_t GET_ENTITY_COORDS              = 0x6C660BB25792A0F9ULL;
constexpr uint64_t GET_ENTITY_HEADING             = 0x91D0AAF83DCF226AULL;
constexpr uint64_t CLEAR_PED_TASKS_IMMEDIATELY    = 0x834CDF67555CB075ULL; // 4 cells
constexpr uint64_t TASK_HANDS_UP                  = 0x865806EF0D154CE6ULL; // 7 cells
constexpr uint64_t TASK_COWER                     = 0x716F71EAC14E0161ULL; // 6 cells
constexpr uint64_t TASK_GUARD_CURRENT_POSITION    = 0x8D1C034BB5A75B85ULL; // 5 cells
constexpr uint64_t TASK_JUMP                      = 0xFB1F984EF51BF79EULL; // 3 cells
constexpr uint64_t TASK_CLIMB                     = 0xBCAEED0E7626033DULL; // 3 cells
constexpr uint64_t TASK_USE_NEAREST_SCENARIO      = 0x9991D4F1CDD40215ULL; // 10 cells
constexpr uint64_t START_SCENARIO_IN_PLACE_HASH   = 0xEDD6EAB0ADB4ABC9ULL; // 8 cells
} // namespace nat

struct PlayerTaskEntry {
    int kind;
    const char* name;
};

constexpr std::array<PlayerTaskEntry, 6> kPlayerActionTasks{{
    {0, "Hands Up"},
    {1, "Cower / Duck"},
    {2, "Guard Stance"},
    {3, "Jump"},
    {4, "Climb / Vault"},
    {5, "Use Nearest World Scenario"},
}};
} // namespace

void AnimationsModule::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    core::OnlineGuard* online,
    render::LinearUI* ui,
    const data::CatalogLoader* catalogs) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;
    ui_ = ui;
    catalogs_ = catalogs;

    reg_->register_page({"animations", "root", "menu.animations"});
    reg_->register_page({"anim_scenarios", "animations", "anim.scenarios_sub"});

    reg_->register_item({"anim.stop_all", "animations", "anim.stop_all", "anim.stop_all_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { stop_all_tasks(); }, {}, ""});

    reg_->register_item({"anim.loop", "animations", "anim.loop", "anim.loop_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return loop_scenario_ ? 1.f : 0.f; },
        [this](float v) { loop_scenario_ = v > 0.5f; }, {}, {}, ""});

    for (size_t i = 0; i < kPlayerActionTasks.size(); ++i) {
        const auto& t = kPlayerActionTasks[i];
        reg_->register_item({"anim.act_" + std::to_string(i), "animations", t.name, "anim.scenario_item_desc",
            FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
            [this, kind = t.kind, name = std::string(t.name)](uint64_t) { play_player_task(kind, name); }, {}, ""});
    }

    reg_->register_item({"anim.scenarios_sub", "animations", "anim.scenarios_sub", "anim.scenarios_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "anim_scenarios"});

    if (catalogs_ && !catalogs_->scenarios().empty()) {
        reg_->register_dynamic_page("anim_scenarios", [this]() -> std::vector<FeatureItem> {
            std::vector<FeatureItem> out;
            const auto& scs = catalogs_->scenarios();
            out.reserve(scs.size());
            for (size_t i = 0; i < scs.size(); ++i) {
                const auto& sc = scs[i];
                FeatureItem it;
                it.id = "anim.custom_" + std::to_string(i);
                it.page_id = "anim_scenarios";
                it.label_key = sc.label;
                it.desc_key = "anim.scenario_item_desc";
                it.kind = FeatureKind::Action;
                it.action = [this, sc](uint64_t) { start_scenario_hash(sc.hash, sc.label); };
                out.push_back(std::move(it));
            }
            return out;
        });
    }
}

void AnimationsModule::stop_all_tasks() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("anim_stop", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_bool(true);
        c.push_bool(true);
        inv_->invoke_guarded(nat::CLEAR_PED_TASKS_IMMEDIATELY, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.animations"), i18n::tr("anim.stop_all"), render::ToastSeverity::Info);
    });
}

void AnimationsModule::play_player_task(int task_kind, const std::string& label) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("anim_player_task", [this, task_kind, label]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;

        // Clear any blocking scenario/task first
        {
            rage::NativeCallContext cl{};
            cl.push_handle(ped);
            cl.push_bool(true);
            cl.push_bool(true);
            inv_->invoke_guarded(nat::CLEAR_PED_TASKS_IMMEDIATELY, cl);
        }

        const int32_t dur = loop_scenario_ ? -1 : 5000;
        switch (task_kind) {
            case 0: { // TASK_HANDS_UP (7 cells)
                rage::NativeCallContext c{};
                c.push_handle(ped);
                c.push_i32(dur);
                c.push_handle({});
                c.push_i32(0);
                c.push_i32(0);
                inv_->invoke_guarded(nat::TASK_HANDS_UP, c);
                break;
            }
            case 1: { // TASK_COWER (6 cells)
                rage::NativeCallContext c{};
                c.push_handle(ped);
                c.push_i32(dur);
                c.push_handle({});
                c.push_i32(0);
                inv_->invoke_guarded(nat::TASK_COWER, c);
                break;
            }
            case 2: { // TASK_GUARD_CURRENT_POSITION (5 cells)
                float heading = 0.f;
                rage::NativeCallContext hc{};
                hc.push_handle(ped);
                if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, hc)) heading = hc.result_f32();
                rage::NativeCallContext c{};
                c.push_handle(ped);
                c.push_f32(heading);
                c.push_f32(3.0f);
                c.push_bool(true);
                inv_->invoke_guarded(nat::TASK_GUARD_CURRENT_POSITION, c);
                break;
            }
            case 3: { // TASK_JUMP (3 cells)
                rage::NativeCallContext c{};
                c.push_handle(ped);
                c.push_bool(true);
                inv_->invoke_guarded(nat::TASK_JUMP, c);
                break;
            }
            case 4: { // TASK_CLIMB (3 cells)
                rage::NativeCallContext c{};
                c.push_handle(ped);
                c.push_bool(true);
                inv_->invoke_guarded(nat::TASK_CLIMB, c);
                break;
            }
            case 5: { // TASK_USE_NEAREST_SCENARIO_TO_COORD (10 cells)
                rage::NativeCallContext gc{};
                gc.push_handle(ped);
                gc.push_bool(true);
                if (inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) {
                    const auto pos = gc.result_vec3_packed();
                    rage::NativeCallContext c{};
                    c.push_handle(ped);
                    c.push_vec3_packed(pos);
                    c.push_f32(15.0f);
                    c.push_i32(dur);
                    c.push_bool(true);
                    c.push_bool(true);
                    c.push_bool(true);
                    c.push_bool(false);
                    inv_->invoke_guarded(nat::TASK_USE_NEAREST_SCENARIO, c);
                }
                break;
            }
            default:
                break;
        }
        if (ui_) ui_->push_toast(i18n::tr("menu.animations"), label, render::ToastSeverity::Success);
    });
}

void AnimationsModule::start_scenario_hash(uint32_t hash, const std::string& label) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("anim_start_scenario", [this, hash, label]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_u32(hash);
        c.push_i32(-1);
        c.push_bool(loop_scenario_);
        c.push_u64(0);
        c.push_f32(0.0f);
        c.push_bool(false);
        inv_->invoke_guarded(nat::START_SCENARIO_IN_PLACE_HASH, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.animations"), label, render::ToastSeverity::Success);
    });
}

} // namespace nvi::modules
