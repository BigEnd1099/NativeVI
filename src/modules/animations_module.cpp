#include "modules/animations_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include <array>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID                  = 0x6471F11FF69D8A77ULL;
constexpr uint64_t CLEAR_PED_TASKS_IMMEDIATELY    = 0x834CDF67555CB075ULL;
constexpr uint64_t START_SCENARIO_IN_PLACE_HASH   = 0xEDD6EAB0ADB4ABC9ULL;
} // namespace nat

struct BuiltinScenario {
    const char* name;
    const char* scenario_key;
};

constexpr std::array<BuiltinScenario, 12> kBuiltinScenarios{{
    {"Smoke Cigarette",   "WORLD_HUMAN_SMOKING"},
    {"Drink Coffee",      "WORLD_HUMAN_AA_COFFEE"},
    {"Lean Against Wall", "WORLD_HUMAN_LEANING"},
    {"Cross Arms / Guard","WORLD_HUMAN_GUARD_STAND"},
    {"Take Photos",       "WORLD_HUMAN_PAPARAZZI"},
    {"Sit On Bench",      "PROP_HUMAN_SEAT_BENCH"},
    {"Clipboard Inspect", "WORLD_HUMAN_CLIPBOARD"},
    {"Flex Muscles",      "WORLD_HUMAN_MUSCLE_FLEX"},
    {"Look Through Binocs","WORLD_HUMAN_BINOCULARS"},
    {"Cheer / Party",     "WORLD_HUMAN_CHEERING"},
    {"Meditate / Yoga",   "WORLD_HUMAN_YOGA"},
    {"Sunbathe",          "WORLD_HUMAN_SUNBATHE"}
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

    reg_->register_item({"anim.scenarios_sub", "animations", "anim.scenarios_sub", "anim.scenarios_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "anim_scenarios"});

    for (size_t i = 0; i < kBuiltinScenarios.size(); ++i) {
        const auto& sc = kBuiltinScenarios[i];
        const uint32_t h = hash::joaat32(sc.scenario_key);
        reg_->register_item({"anim.sc_" + std::to_string(i), "anim_scenarios", sc.name, "anim.scenario_item_desc",
            FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
            [this, h, name = std::string(sc.name)](uint64_t) { start_scenario_hash(h, name); }, {}, ""});
    }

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
