// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/weapons_module.hpp"
#include "common/i18n.hpp"
#include "common/logger.hpp"
#include "data/catalog_search.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID               = 0x6471F11FF69D8A77ULL;
constexpr uint64_t SET_PED_INF_AMMO_ALL        = 0xB97496400434A90CULL;
constexpr uint64_t SET_PED_INF_AMMO_CLIP       = 0x494358BE0455E1F9ULL;
constexpr uint64_t SET_EXPLOSIVE_AMMO_CHEAT    = 0xFC2FB742A0E6A6F3ULL;
constexpr uint64_t SET_DAMAGE_MOD_TYPE         = 0x382010F8E2E729CBULL;
constexpr uint64_t INV_GET_INVENTORY_ID        = 0x5C09919CEC2DCB5DULL;
constexpr uint64_t INV_ADD_ITEM_TO_PED         = 0xCB938A84ADA7AA53ULL;
constexpr uint64_t INV_APPLY_UPDATES           = 0x1CBAF3CD83359F0EULL;
constexpr uint64_t SET_LONGARM_CARRY_LIMIT     = 0x8534B36C6846E0EFULL;
constexpr uint64_t RESET_LONGARM_CARRY_LIMIT   = 0xE099B0504524EC04ULL;
constexpr uint64_t GIVE_WEAPON_WITH_OPTIONS    = 0xF6B90B9A3B4F8493ULL; // args=10
constexpr uint64_t SET_CURRENT_PED_WEAPON      = 0xAB6883F352096D4DULL; // args=8
constexpr uint64_t IS_WEAPON_VALID             = 0xA30CCB4C6C838EE9ULL; // u32->b
constexpr uint64_t HAS_PED_GOT_WEAPON          = 0x770BD74372134FD0ULL; // h,u32,i32,b->b
constexpr uint64_t REMOVE_ALL_PED_WEAPONS      = 0xB6BD7F776A5B4AECULL;
constexpr uint64_t IS_PED_SHOOTING             = 0x32F80E5ECB9E97D7ULL;
constexpr uint64_t GET_GAMEPLAY_CAM_COORD      = 0xF467A691A6ACDFDFULL;
constexpr uint64_t GET_GAMEPLAY_CAM_ROT        = 0xA7D6A859FDAD2D4AULL;
constexpr uint64_t ADD_EXPLOSION               = 0x6256DACF8290A709ULL;
constexpr uint64_t FORCE_LIGHTNING_AT_COORDS   = 0x2E86A683986BCAC8ULL;
constexpr uint64_t SET_ENTITY_COORDS_NO_OFF    = 0x53E25C7ADC65CCAEULL;
} // namespace nat

constexpr std::array<const char*, 4> kImpactLabels{{"Off", "Teleport Gun", "Explosion Gun", "Lightning Gun"}};
} // namespace

void WeaponsModule::init(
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

    reg_->register_page({"weapons", "root", "menu.weapons"});
    reg_->register_page({"weapon_catalog", "weapons", "weapons.catalog_sub"});

    reg_->register_item({"weapons.infinite_ammo", "weapons", "weapons.infinite_ammo", "weapons.infinite_ammo_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return infinite_ammo_ ? 1.f : 0.f; },
        [this](float v) { infinite_ammo_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"weapons.no_reload", "weapons", "weapons.no_reload", "weapons.no_reload_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return no_reload_ ? 1.f : 0.f; },
        [this](float v) { no_reload_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"weapons.explosive_ammo", "weapons", "weapons.explosive_ammo", "weapons.explosive_ammo_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return explosive_ammo_ ? 1.f : 0.f; },
        [this](float v) { explosive_ammo_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"weapons.damage_mult", "weapons", "weapons.damage_mult", "weapons.damage_mult_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 1.f, 10.f, 0.5f, "%.1fx",
        [this]() { return damage_mult_; },
        [this](float v) { damage_mult_ = std::clamp(v, 1.f, 10.f); }, {}, {}, ""});

    reg_->register_item({"weapons.longarm_limit", "weapons", "weapons.longarm_limit", "weapons.longarm_limit_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return unlimited_longarms_ ? 1.f : 0.f; },
        [this](float v) { unlimited_longarms_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"weapons.impact_mode", "weapons", "weapons.impact_mode", "weapons.impact_mode_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 3.f, 1.f, "",
        [this]() { return static_cast<float>(static_cast<int>(impact_mode_)); },
        [this](float v) {
            int idx = ((static_cast<int>(std::lround(v)) % 4) + 4) % 4;
            impact_mode_ = static_cast<ImpactGunMode>(idx);
        },
        {},
        [this]() { return std::string(kImpactLabels[static_cast<size_t>(impact_mode_)]); },
        ""});

    reg_->register_item({"weapons.give_all", "weapons", "weapons.give_all", "weapons.give_all_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { give_all_weapons(); }, {}, ""});

    reg_->register_item({"weapons.remove_all", "weapons", "weapons.remove_all", "weapons.remove_all_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (!fibers_ || (online_ && online_->is_blocked())) return;
            fibers_->spawn_job("weapons_clear", [this]() {
                rage::NativeCallContext pc{};
                if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
                const auto ped = pc.result_handle();
                if (!ped.valid()) return;
                rage::NativeCallContext rm{};
                rm.push_handle(ped);
                rm.push_i32(0);
                rm.push_bool(true);
                inv_->invoke_guarded(nat::REMOVE_ALL_PED_WEAPONS, rm);
                if (ui_) ui_->push_toast(i18n::tr("menu.weapons"), i18n::tr("weapons.remove_all"), render::ToastSeverity::Info);
            });
        }, {}, ""});

    reg_->register_item({"weapons.catalog_sub", "weapons", "weapons.catalog_sub", "weapons.catalog_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "weapon_catalog"});

    reg_->register_dynamic_page("weapon_catalog", [this]() -> std::vector<FeatureItem> {
        std::vector<FeatureItem> out;
        if (!catalogs_) return out;
        const auto& weaps = catalogs_->weapons();
        out.reserve(weaps.size());
        for (size_t i = 0; i < weaps.size(); ++i) {
            if (i < valid_mask_.size() && valid_mask_[i] == 1) continue; // hide ammo-only entries in live build
            const auto& w = weaps[i];
            FeatureItem it;
            it.id = "weapons.cat_" + std::to_string(i);
            it.page_id = "weapon_catalog";
            it.label_key = w.name;
            it.desc_key = "weapons.catalog_item_desc";
            it.kind = FeatureKind::Action;
            it.action = [this, w](uint64_t) { give_weapon_by_hash(w.hash, w.name); };
            out.push_back(std::move(it));
        }
        return out;
    });

    reg_->register_search_provider("weapons", [this](std::string_view q, std::vector<FeatureItem>& out, size_t max_add) {
        if (!catalogs_) return;
        size_t added = 0;
        const auto& weaps = catalogs_->weapons();
        for (size_t i = 0; i < weaps.size() && added < max_add; ++i) {
            if (i < valid_mask_.size() && valid_mask_[i] == 1) continue;
            const auto& w = weaps[i];
            if (data::contains_ascii_ci(w.name, q)) {
                FeatureItem it;
                it.id = "weapons.cat_" + std::to_string(i);
                it.page_id = "weapon_catalog";
                it.label_key = w.name;
                it.desc_key = "weapons.catalog_item_desc";
                it.kind = FeatureKind::Action;
                it.action = [this, w](uint64_t) { give_weapon_by_hash(w.hash, w.name); };
                out.push_back(std::move(it));
                ++added;
            }
        }
    });

    if (catalogs_) {
        valid_mask_.assign(catalogs_->weapons().size(), 0);
        validate_cursor_ = 0;
    }
}

void WeaponsModule::give_weapon_by_hash(uint32_t weapon_hash, const std::string& label) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("give_weapon", [this, weapon_hash, label]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;

        bool is_valid = true;
        if (inv_->backend() != rage::InvokeBackend::MockPreview) {
            rage::NativeCallContext vc{};
            vc.push_u32(weapon_hash);
            if (inv_->invoke_guarded(nat::IS_WEAPON_VALID, vc)) {
                is_valid = vc.result_bool();
            }
        }

        // VI_GIVE_ITEM_TO_PED_ASYNC requires 10 arg cells (ped[2] + 8 params)
        rage::NativeCallContext gw{};
        gw.push_handle(ped);
        gw.push_u32(weapon_hash);
        gw.push_i32(999);
        gw.push_bool(true);
        gw.push_bool(true);
        gw.push_u32(0);
        gw.push_bool(false);
        gw.push_bool(false);
        gw.push_i32(0);
        inv_->invoke_guarded(nat::GIVE_WEAPON_WITH_OPTIONS, gw);

        if (inv_->backend() != rage::InvokeBackend::MockPreview) {
            fibers_->yield_ms(120);
        }

        auto check_has = [&]() -> bool {
            rage::NativeCallContext hc{};
            hc.push_handle(ped);
            hc.push_u32(weapon_hash);
            hc.push_i32(0);
            hc.push_bool(false);
            return inv_->invoke_guarded(nat::HAS_PED_GOT_WEAPON, hc) && hc.result_bool();
        };

        bool got = check_has();
        if (!got) {
            uint64_t out_guid[2]{};
            rage::NativeCallContext ai{};
            ai.push_handle(ped);
            ai.push_u32(weapon_hash);
            ai.push_u64(reinterpret_cast<uint64_t>(out_guid));
            ai.push_i32(1);
            inv_->invoke_guarded(nat::INV_ADD_ITEM_TO_PED, ai);

            rage::NativeCallContext upd{};
            inv_->invoke_guarded(nat::INV_APPLY_UPDATES, upd);
            if (inv_->backend() != rage::InvokeBackend::MockPreview) {
                fibers_->yield_ms(120);
            }
            got = check_has();
        }

        // Equip weapon in player's hands (args=8)
        rage::NativeCallContext eq{};
        eq.push_handle(ped);
        eq.push_u32(weapon_hash);
        eq.push_bool(true);
        eq.push_i32(0);
        eq.push_bool(true);
        eq.push_bool(false);
        eq.push_i32(0);
        inv_->invoke_guarded(nat::SET_CURRENT_PED_WEAPON, eq);

        NVI_LOG_INFO("WeaponGive: hash=0x%08X (%s) valid=%d got=%d",
                     weapon_hash, label.c_str(), is_valid ? 1 : 0, got ? 1 : 0);
        if (ui_) {
            if (!is_valid && !got) {
                ui_->push_toast(i18n::tr("menu.weapons"), label + " [Not a weapon]", render::ToastSeverity::Warn);
            } else {
                ui_->push_toast(i18n::tr("menu.weapons"), label, render::ToastSeverity::Success);
            }
        }
    });
}

void WeaponsModule::give_all_weapons() {
    if (!fibers_ || !catalogs_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("give_all_weapons", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;

        int given = 0;
        const auto& weaps = catalogs_->weapons();
        for (size_t i = 0; i < weaps.size(); ++i) {
            const auto& w = weaps[i];
            if (inv_->backend() != rage::InvokeBackend::MockPreview) {
                rage::NativeCallContext vc{};
                vc.push_u32(w.hash);
                if (!inv_->invoke_guarded(nat::IS_WEAPON_VALID, vc) || !vc.result_bool()) {
                    if (i < valid_mask_.size()) valid_mask_[i] = 1;
                    continue;
                }
            }
            rage::NativeCallContext gw{};
            gw.push_handle(ped);
            gw.push_u32(w.hash);
            gw.push_i32(999);
            gw.push_bool(false);
            gw.push_bool(true);
            gw.push_u32(0);
            gw.push_bool(false);
            gw.push_bool(false);
            gw.push_i32(0);
            inv_->invoke_guarded(nat::GIVE_WEAPON_WITH_OPTIONS, gw);
            ++given;
            if ((given % 16) == 0 && inv_->backend() != rage::InvokeBackend::MockPreview) {
                fibers_->yield_ms(30);
            }
        }
        NVI_LOG_INFO("WeaponGiveAll: queued %d valid weapons", given);
        if (ui_) ui_->push_toast(i18n::tr("menu.weapons"), i18n::tr("weapons.give_all"), render::ToastSeverity::Success);
    });
}

void WeaponsModule::on_script_tick(double) {
    if (!inv_ || (online_ && online_->is_blocked())) return;

    // Progressively filter ammo-only hashes out of weapon_catalog using IS_WEAPON_VALID
    if (catalogs_ && validate_cursor_ < valid_mask_.size() &&
        inv_->backend() != rage::InvokeBackend::MockPreview) {
        const auto& weaps = catalogs_->weapons();
        const size_t end = std::min(validate_cursor_ + 40, valid_mask_.size());
        for (; validate_cursor_ < end; ++validate_cursor_) {
            rage::NativeCallContext vc{};
            vc.push_u32(weaps[validate_cursor_].hash);
            const bool ok = inv_->invoke_guarded(nat::IS_WEAPON_VALID, vc) && vc.result_bool();
            valid_mask_[validate_cursor_] = ok ? 2 : 1;
        }
    }

    rage::NativeCallContext pc{};
    if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
    const auto ped = pc.result_handle();
    if (!ped.valid()) return;

    if (infinite_ammo_ || dirty_inf_ammo_) {
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_bool(infinite_ammo_);
        inv_->invoke_guarded(nat::SET_PED_INF_AMMO_ALL, c);
        dirty_inf_ammo_ = infinite_ammo_;
    }

    if (no_reload_ || dirty_no_reload_) {
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_bool(no_reload_);
        inv_->invoke_guarded(nat::SET_PED_INF_AMMO_CLIP, c);
        dirty_no_reload_ = no_reload_;
    }

    if (explosive_ammo_ || dirty_explosive_) {
        rage::NativeCallContext c{};
        c.push_u32(0);
        c.push_bool(explosive_ammo_);
        inv_->invoke_guarded(nat::SET_EXPLOSIVE_AMMO_CHEAT, c);
        dirty_explosive_ = explosive_ammo_;
    }

    if (unlimited_longarms_ || dirty_longarms_) {
        rage::NativeCallContext iv{};
        iv.push_handle(ped);
        if (inv_->invoke_guarded(nat::INV_GET_INVENTORY_ID, iv)) {
            const int32_t inv_id = iv.result_i32();
            rage::NativeCallContext c{};
            c.push_i32(inv_id);
            if (unlimited_longarms_) {
                c.push_u32(20U);
                inv_->invoke_guarded(nat::SET_LONGARM_CARRY_LIMIT, c);
            } else {
                inv_->invoke_guarded(nat::RESET_LONGARM_CARRY_LIMIT, c);
            }
        }
        dirty_longarms_ = unlimited_longarms_;
    }

    if (std::fabs(damage_mult_ - 1.0f) > 0.05f || dirty_damage_) {
        for (int32_t dt = 0; dt <= 18; ++dt) {
            rage::NativeCallContext dm{};
            dm.push_handle(ped);
            dm.push_i32(dt);
            dm.push_f32(damage_mult_);
            inv_->invoke_guarded(nat::SET_DAMAGE_MOD_TYPE, dm);
        }
        dirty_damage_ = std::fabs(damage_mult_ - 1.0f) > 0.05f;
    }

    if (impact_mode_ != ImpactGunMode::Off) {
        rage::NativeCallContext sh{};
        sh.push_handle(ped);
        const bool shooting = inv_->invoke_guarded(nat::IS_PED_SHOOTING, sh) && sh.result_bool();
        if (shooting && !prev_shooting_) {
            rage::NativeCallContext cc{};
            rage::NativeCallContext rc{};
            rc.push_i32(2);
            if (inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_COORD, cc) &&
                inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_ROT, rc)) {
                const auto cam_pos = cc.result_vec3_packed();
                const auto cam_rot = rc.result_vec3_packed();
                const float cx = std::cos(cam_rot.x);
                const float dx = -std::sin(cam_rot.z) * cx;
                const float dy = std::cos(cam_rot.z) * cx;
                const float dz = std::sin(cam_rot.x);
                const float dist = (impact_mode_ == ImpactGunMode::Teleport) ? 25.0f : 45.0f;
                const rage::Vec3 hit{cam_pos.x + dx * dist, cam_pos.y + dy * dist, cam_pos.z + dz * dist};

                if (impact_mode_ == ImpactGunMode::Teleport) {
                    rage::NativeCallContext tp{};
                    tp.push_handle(ped);
                    tp.push_vec3_packed(hit);
                    tp.push_bool(false);
                    tp.push_bool(false);
                    tp.push_bool(false);
                    tp.push_f32(0.0f);
                    inv_->invoke_guarded(nat::SET_ENTITY_COORDS_NO_OFF, tp);
                } else if (impact_mode_ == ImpactGunMode::Explosion) {
                    rage::NativeCallContext ex{};
                    ex.push_vec3_packed(hit);
                    ex.push_i32(0);
                    ex.push_f32(3.5f);
                    ex.push_bool(true);
                    ex.push_bool(false);
                    ex.push_f32(0.6f);
                    inv_->invoke_guarded(nat::ADD_EXPLOSION, ex);
                } else if (impact_mode_ == ImpactGunMode::Lightning) {
                    rage::NativeCallContext ls{};
                    ls.push_vec3_packed(hit);
                    inv_->invoke_guarded(nat::FORCE_LIGHTNING_AT_COORDS, ls);
                }
            }
        }
        prev_shooting_ = shooting;
    } else {
        prev_shooting_ = false;
    }
}

void WeaponsModule::shutdown() {
    infinite_ammo_ = false;
    no_reload_ = false;
    explosive_ammo_ = false;
    unlimited_longarms_ = false;
    damage_mult_ = 1.0f;
    impact_mode_ = ImpactGunMode::Off;
    on_script_tick(0.0);
}

} // namespace nvi::modules
