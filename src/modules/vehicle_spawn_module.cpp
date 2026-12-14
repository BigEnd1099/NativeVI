// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/vehicle_spawn_module.hpp"
#include "modules/vehicle_options_module.hpp"
#include "common/i18n.hpp"
#include "common/logger.hpp"
#include "data/catalog_search.hpp"
#include <cmath>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t DOES_ENTITY_EXIST        = 0xD1F0E9882BD42914ULL;
constexpr uint64_t GET_ENTITY_COORDS        = 0x6C660BB25792A0F9ULL;
constexpr uint64_t GET_ENTITY_HEADING       = 0x91D0AAF83DCF226AULL;
constexpr uint64_t SET_PED_INTO_VEHICLE     = 0x61E3F9C208A4F29DULL;
constexpr uint64_t SET_VEHICLE_ENGINE_ON    = 0x3465D18749B305EBULL;
constexpr uint64_t DELETE_VEHICLE           = 0x73B58F071DF56F62ULL;
constexpr uint64_t SET_PETROL_FRACTION      = 0x27AF2B2CB362AC7BULL;
constexpr uint64_t OVERRIDE_NITROUS_CAP     = 0x20040CD6E8318D64ULL;
constexpr uint64_t SET_NITROUS_LEVEL        = 0xF8608BD96BB7A1E7ULL;
} // namespace nat
} // namespace

void VehicleSpawnModule::init(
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

    reg_->register_page({"veh_spawn", "root", "menu.veh_spawn"});

    reg_->register_item({"vspawn.warp", "veh_spawn", "vspawn.warp", "vspawn.warp_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return warp_into_seat_ ? 1.f : 0.f; },
        [this](float v) { warp_into_seat_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vspawn.unlock", "veh_spawn", "vspawn.unlock", "vspawn.unlock_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return unlock_hotwire_ ? 1.f : 0.f; },
        [this](float v) { unlock_hotwire_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vspawn.auto_remove_tracker", "veh_spawn", "vspawn.auto_remove_tracker", "vspawn.auto_remove_tracker_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return auto_remove_tracker_ ? 1.f : 0.f; },
        [this](float v) { auto_remove_tracker_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vspawn.del_prev", "veh_spawn", "vspawn.del_prev", "vspawn.del_prev_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return delete_previous_ ? 1.f : 0.f; },
        [this](float v) { delete_previous_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vspawn.max_nitro", "veh_spawn", "vspawn.max_nitro", "vspawn.max_nitro_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return max_fuel_nitro_ ? 1.f : 0.f; },
        [this](float v) { max_fuel_nitro_ = v > 0.5f; }, {}, {}, ""});

    if (catalogs_) {
        const auto& cats = catalogs_->vehicle_categories();
        for (size_t c = 0; c < cats.size(); ++c) {
            const std::string pg_id = "vspawn_cat_" + std::to_string(c);
            const std::string& cname = cats[c].name;
            reg_->register_page({pg_id, "veh_spawn", cname});
            reg_->register_item({"vspawn.cat_" + std::to_string(c), "veh_spawn", cname, "vspawn.category_desc",
                FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, pg_id});

            reg_->register_dynamic_page(pg_id, [this, c, pg_id]() -> std::vector<FeatureItem> {
                std::vector<FeatureItem> out;
                if (!catalogs_) return out;
                const auto& grp = catalogs_->vehicle_categories()[c];
                const auto& vehs = catalogs_->vehicles();
                out.reserve(grp.indices.size());
                for (size_t idx : grp.indices) {
                    const auto& v = vehs[idx];
                    FeatureItem it;
                    it.id = "vspawn.m_" + v.model;
                    it.page_id = pg_id;
                    it.label_key = v.display_name;
                    it.desc_key = v.model;
                    it.kind = FeatureKind::Action;
                    it.action = [this, v](uint64_t) { spawn_vehicle(v.hash, v.display_name); };
                    out.push_back(std::move(it));
                }
                return out;
            });
        }

        reg_->register_search_provider("vehicles", [this](std::string_view q, std::vector<FeatureItem>& out, size_t max_add) {
            if (!catalogs_) return;
            size_t added = 0;
            for (const auto& v : catalogs_->vehicles()) {
                if (added >= max_add) break;
                if (data::contains_ascii_ci(v.display_name, q) || data::contains_ascii_ci(v.model, q)) {
                    FeatureItem it;
                    it.id = "vspawn.m_" + v.model;
                    it.page_id = "veh_spawn";
                    it.label_key = v.display_name;
                    it.desc_key = v.model;
                    it.kind = FeatureKind::Action;
                    it.action = [this, v](uint64_t) { spawn_vehicle(v.hash, v.display_name); };
                    it.dynamic_label = [v]() { return v.category; };
                    out.push_back(std::move(it));
                    ++added;
                }
            }
        });
    }
}

void VehicleSpawnModule::spawn_vehicle(uint64_t model_hash, const std::string& label) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("spawn_vehicle", [this, model_hash, label]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;

        if (delete_previous_ && last_spawned_.valid()) {
            rage::NativeCallContext ex{};
            ex.push_handle(last_spawned_);
            if (inv_->invoke_guarded(nat::DOES_ENTITY_EXIST, ex) && ex.result_bool()) {
                rage::NativeCallContext dv{};
                dv.push_handle(last_spawned_);
                inv_->invoke_guarded(nat::DELETE_VEHICLE, dv);
            }
            last_spawned_ = {};
        }

        rage::NativeCallContext gc{};
        gc.push_handle(ped);
        gc.push_bool(true);
        if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
        rage::Vec3 pos = gc.result_vec3_packed();

        float heading = 0.0f;
        rage::NativeCallContext hc{};
        hc.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, hc)) heading = hc.result_f32();

        pos.x += -std::sin(heading) * 4.5f;
        pos.y += std::cos(heading) * 4.5f;

        rage::EntityHandle veh{};
        NVI_LOG_INFO("VehicleSpawn: spawning model=0x%016llX (%s)",
                     static_cast<unsigned long long>(model_hash), label.c_str());
        if (!inv_->spawn_vehicle(model_hash, pos, heading, veh) || !veh.valid()) {
            NVI_LOG_WARN("VehicleSpawn: spawn_vehicle failed for %s", label.c_str());
            if (ui_) ui_->push_toast(i18n::tr("menu.veh_spawn"), label + " [ERR]", render::ToastSeverity::Error);
            return;
        }
        last_spawned_ = veh;
        NVI_LOG_INFO("VehicleSpawn: spawned veh=(0x%llX,0x%llX), claiming ownership & disarming tracker",
                     static_cast<unsigned long long>(veh.lo), static_cast<unsigned long long>(veh.hi));

        // Apply ownership/door unlock and optionally auto-strip factory GPS trackers (e.g. Thrax)
        VehicleOptionsModule::claim_vehicle_ownership(inv_, veh, ped, unlock_hotwire_);
        if (auto_remove_tracker_) {
            VehicleOptionsModule::strip_tracker_only(inv_, veh);
        }

        if (unlock_hotwire_) {
            rage::NativeCallContext eng{};
            eng.push_handle(veh);
            eng.push_bool(true);
            eng.push_bool(true);
            eng.push_bool(false);
            inv_->invoke_guarded(nat::SET_VEHICLE_ENGINE_ON, eng);
        }

        if (max_fuel_nitro_) {
            rage::NativeCallContext pf{};
            pf.push_handle(veh);
            pf.push_f32(1.0f);
            inv_->invoke_guarded(nat::SET_PETROL_FRACTION, pf);

            rage::NativeCallContext nc{};
            nc.push_handle(veh);
            nc.push_f32(100.0f);
            inv_->invoke_guarded(nat::OVERRIDE_NITROUS_CAP, nc);

            rage::NativeCallContext nl{};
            nl.push_handle(veh);
            nl.push_f32(1.0f);
            inv_->invoke_guarded(nat::SET_NITROUS_LEVEL, nl);
        }

        if (warp_into_seat_) {
            NVI_LOG_INFO("VehicleSpawn: warping ped into driver seat");
            rage::NativeCallContext wrp{};
            wrp.push_handle(ped);
            wrp.push_handle(veh);
            wrp.push_i32(-1);
            inv_->invoke_guarded(nat::SET_PED_INTO_VEHICLE, wrp);
        }

        // In live game, re-check once after 1.2 s so spawn-time presets cannot re-arm a tracker/stolen flag.
        if (inv_->backend() != rage::InvokeBackend::MockPreview && fibers_) {
            fibers_->yield_ms(1200);
            rage::NativeCallContext ex{};
            ex.push_handle(veh);
            if (inv_->invoke_guarded(nat::DOES_ENTITY_EXIST, ex) && ex.result_bool()) {
                VehicleOptionsModule::claim_vehicle_ownership(inv_, veh, ped, unlock_hotwire_);
                if (auto_remove_tracker_) {
                    VehicleOptionsModule::strip_tracker_only(inv_, veh);
                }
            }
        }

        NVI_LOG_INFO("VehicleSpawn: completed %s", label.c_str());
        if (ui_) ui_->push_toast(i18n::tr("menu.veh_spawn"), label, render::ToastSeverity::Success);
    });
}

} // namespace nvi::modules
