// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/wardrobe_module.hpp"
#include "common/i18n.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID                    = 0x6471F11FF69D8A77ULL;
constexpr uint64_t CLEAR_PED_BLOOD_DAMAGE           = 0x5A5BA7E8701DD98AULL;
constexpr uint64_t CLEAR_PED_ENV_DIRT               = 0x597BAD5A9A7A26AAULL;
constexpr uint64_t CLEAR_PED_WETNESS                = 0x255BC181638DF889ULL;
constexpr uint64_t SET_OUTFIT_DIRT_LEVEL            = 0x93CA7214A2F6FBF2ULL;
constexpr uint64_t SET_OUTFIT_WETNESS_LEVEL         = 0xF035151831499B64ULL;
constexpr uint64_t SET_PRESET_OUTFIT_FOR_PED        = 0x047A20AA90AD25A6ULL;
constexpr uint64_t REQUEST_OUTFIT_COLLECTION        = 0xF3C87E2F9F2FF6B1ULL;
constexpr uint64_t COPY_PED_OUTFIT_TO_COLLECTION    = 0xB50C7619AE6B8700ULL;
constexpr uint64_t FORCE_APPLY_OUTFIT_FROM_COLL     = 0x445E49C55E96BD9EULL;
constexpr uint64_t RELEASE_OUTFIT_COLLECTION        = 0x8D7FC24751107432ULL;
} // namespace nat
} // namespace

void WardrobeModule::init(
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

    load_presets();

    reg_->register_page({"wardrobe", "root", "menu.wardrobe"});
    reg_->register_page({"wardrobe_presets", "wardrobe", "wardrobe.saved_sub"});

    reg_->register_item({"wardrobe.clean_now", "wardrobe", "wardrobe.clean_now", "wardrobe.clean_now_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { clean_ped_now(); }, {}, ""});

    reg_->register_item({"wardrobe.keep_clean", "wardrobe", "wardrobe.keep_clean", "wardrobe.keep_clean_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return keep_clean_ ? 1.f : 0.f; },
        [this](float v) { keep_clean_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"wardrobe.dirt_level", "wardrobe", "wardrobe.dirt_level", "wardrobe.dirt_level_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, 0.f, 1.f, 0.1f, "%.1f",
        [this]() { return dirt_level_; },
        [this](float v) {
            dirt_level_ = std::clamp(v, 0.f, 1.f);
            dirty_dirt_ = true;
        }, {}, {}, ""});

    reg_->register_item({"wardrobe.wetness_level", "wardrobe", "wardrobe.wetness_level", "wardrobe.wetness_level_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, 0.f, 1.f, 0.1f, "%.1f",
        [this]() { return wetness_level_; },
        [this](float v) {
            wetness_level_ = std::clamp(v, 0.f, 1.f);
            dirty_wet_ = true;
        }, {}, {}, ""});

    reg_->register_item({"wardrobe.preset_idx", "wardrobe", "wardrobe.preset_idx", "wardrobe.preset_idx_desc",
        FeatureKind::IntSlider, FeatureFlag::None, 0.f, 15.f, 1.f, "#%d",
        [this]() { return static_cast<float>(preset_idx_); },
        [this](float v) {
            preset_idx_ = std::clamp(static_cast<int32_t>(std::lround(v)), 0, 15);
            apply_preset_outfit(preset_idx_);
        }, {}, {}, ""});

    reg_->register_item({"wardrobe.capture_snap", "wardrobe", "wardrobe.capture_snap", "wardrobe.capture_snap_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { capture_snapshot(); }, {}, ""});

    reg_->register_item({"wardrobe.restore_snap", "wardrobe", "wardrobe.restore_snap", "wardrobe.restore_snap_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { restore_snapshot(); }, {}, ""});

    reg_->register_item({"wardrobe.saved_sub", "wardrobe", "wardrobe.saved_sub", "wardrobe.saved_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "wardrobe_presets"});

    reg_->register_item({"wardrobe.save_preset", "wardrobe_presets", "wardrobe.save_preset", "wardrobe.save_preset_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            char nb[48]{};
            std::snprintf(nb, sizeof(nb), "Outfit #%zu (Preset %d)", presets_.size() + 1, preset_idx_);
            presets_.push_back(SavedOutfitPreset{nb, preset_idx_, dirt_level_, wetness_level_});
            save_presets();
            if (ui_) ui_->push_toast(i18n::tr("menu.wardrobe"), nb, render::ToastSeverity::Success);
        }, {}, ""});

    reg_->register_dynamic_page("wardrobe_presets", [this]() -> std::vector<FeatureItem> {
        std::vector<FeatureItem> out;
        for (size_t i = 0; i < presets_.size(); ++i) {
            const auto& pr = presets_[i];
            FeatureItem it;
            it.id = "wardrobe.pr_" + std::to_string(i);
            it.page_id = "wardrobe_presets";
            it.label_key = pr.name;
            it.desc_key = "wardrobe.saved_item_desc";
            it.kind = FeatureKind::Action;
            it.action = [this, pr](uint64_t) {
                preset_idx_ = pr.preset_idx;
                dirt_level_ = pr.dirt;
                wetness_level_ = pr.wetness;
                dirty_dirt_ = true;
                dirty_wet_ = true;
                apply_preset_outfit(preset_idx_);
            };
            out.push_back(std::move(it));
        }
        return out;
    });
}

void WardrobeModule::clean_ped_now() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    dirt_level_ = 0.0f;
    wetness_level_ = 0.0f;
    fibers_->spawn_job("wardrobe_clean", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        for (uint64_t h : {nat::CLEAR_PED_BLOOD_DAMAGE, nat::CLEAR_PED_ENV_DIRT, nat::CLEAR_PED_WETNESS}) {
            rage::NativeCallContext c{};
            c.push_handle(ped);
            inv_->invoke_guarded(h, c);
        }
        rage::NativeCallContext dl{};
        dl.push_handle(ped);
        dl.push_f32(0.0f);
        inv_->invoke_guarded(nat::SET_OUTFIT_DIRT_LEVEL, dl);
        rage::NativeCallContext wl{};
        wl.push_handle(ped);
        wl.push_f32(0.0f);
        inv_->invoke_guarded(nat::SET_OUTFIT_WETNESS_LEVEL, wl);
        if (ui_) ui_->push_toast(i18n::tr("menu.wardrobe"), i18n::tr("wardrobe.clean_now"), render::ToastSeverity::Success);
    });
}

void WardrobeModule::apply_preset_outfit(int32_t idx) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("wardrobe_preset", [this, idx]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_i32(idx);
        inv_->invoke_guarded(nat::SET_PRESET_OUTFIT_FOR_PED, c);
    });
}

void WardrobeModule::capture_snapshot() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("wardrobe_capture", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        if (snapshot_collection_ != 0) {
            rage::NativeCallContext rel{};
            rel.push_u64(snapshot_collection_);
            inv_->invoke_guarded(nat::RELEASE_OUTFIT_COLLECTION, rel);
            snapshot_collection_ = 0;
        }
        rage::NativeCallContext req{};
        req.push_i32(0);
        if (inv_->invoke_guarded(nat::REQUEST_OUTFIT_COLLECTION, req)) {
            snapshot_collection_ = req.result_u64();
            if (snapshot_collection_ != 0) {
                rage::NativeCallContext cp{};
                cp.push_handle(ped);
                cp.push_u64(snapshot_collection_);
                inv_->invoke_guarded(nat::COPY_PED_OUTFIT_TO_COLLECTION, cp);
            }
        }
        if (ui_) ui_->push_toast(i18n::tr("menu.wardrobe"), i18n::tr("wardrobe.capture_snap"), render::ToastSeverity::Success);
    });
}

void WardrobeModule::restore_snapshot() {
    if (!fibers_ || snapshot_collection_ == 0 || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("wardrobe_restore", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext ap{};
        ap.push_handle(ped);
        ap.push_u64(snapshot_collection_);
        inv_->invoke_guarded(nat::FORCE_APPLY_OUTFIT_FROM_COLL, ap);
        if (ui_) ui_->push_toast(i18n::tr("menu.wardrobe"), i18n::tr("wardrobe.restore_snap"), render::ToastSeverity::Info);
    });
}

void WardrobeModule::on_script_tick(double) {
    if (!inv_ || (online_ && online_->is_blocked())) return;
    rage::NativeCallContext pc{};
    if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
    const auto ped = pc.result_handle();
    if (!ped.valid()) return;

    if (keep_clean_) {
        for (uint64_t h : {nat::CLEAR_PED_BLOOD_DAMAGE, nat::CLEAR_PED_ENV_DIRT, nat::CLEAR_PED_WETNESS}) {
            rage::NativeCallContext c{};
            c.push_handle(ped);
            inv_->invoke_guarded(h, c);
        }
    } else {
        if (dirty_dirt_) {
            rage::NativeCallContext dl{};
            dl.push_handle(ped);
            dl.push_f32(dirt_level_);
            inv_->invoke_guarded(nat::SET_OUTFIT_DIRT_LEVEL, dl);
            dirty_dirt_ = false;
        }
        if (dirty_wet_) {
            rage::NativeCallContext wl{};
            wl.push_handle(ped);
            wl.push_f32(wetness_level_);
            inv_->invoke_guarded(nat::SET_OUTFIT_WETNESS_LEVEL, wl);
            dirty_wet_ = false;
        }
    }
}

void WardrobeModule::shutdown() {
    keep_clean_ = false;
    if (inv_ && snapshot_collection_ != 0) {
        rage::NativeCallContext rel{};
        rel.push_u64(snapshot_collection_);
        inv_->invoke_guarded(nat::RELEASE_OUTFIT_COLLECTION, rel);
        snapshot_collection_ = 0;
    }
}

void WardrobeModule::load_presets() {
    presets_.clear();
    auto doc = json::parse_file(paths::user_data_root() / L"outfits.json");
    if (!doc || !doc->is_array()) return;
    for (const auto& item : doc->as_array()) {
        if (!item.is_object()) continue;
        SavedOutfitPreset pr;
        pr.name = item.get_string("name", "Outfit");
        const auto* pf = item.find("preset");
        const auto* df = item.find("dirt");
        const auto* wf = item.find("wetness");
        pr.preset_idx = pf ? static_cast<int32_t>(pf->as_i64(0)) : 0;
        pr.dirt = static_cast<float>(df ? df->as_number(0.0) : 0.0);
        pr.wetness = static_cast<float>(wf ? wf->as_number(0.0) : 0.0);
        presets_.push_back(std::move(pr));
    }
}

void WardrobeModule::save_presets() const {
    json::Array arr;
    for (const auto& pr : presets_) {
        json::Object o;
        o["name"] = json::Value(pr.name);
        o["preset"] = json::Value(static_cast<int>(pr.preset_idx));
        o["dirt"] = json::Value(static_cast<double>(pr.dirt));
        o["wetness"] = json::Value(static_cast<double>(pr.wetness));
        arr.emplace_back(std::move(o));
    }
    json::write_file(paths::user_data_root() / L"outfits.json", json::Value(std::move(arr)));
}

} // namespace nvi::modules
