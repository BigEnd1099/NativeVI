// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/peds_module.hpp"
#include "common/i18n.hpp"
#include "common/logger.hpp"
#include "data/catalog_search.hpp"
#include <cmath>
#include <cstdio>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t DOES_ENTITY_EXIST        = 0xD1F0E9882BD42914ULL;
constexpr uint64_t GET_ENTITY_COORDS        = 0x6C660BB25792A0F9ULL;
constexpr uint64_t GET_ENTITY_HEADING       = 0x91D0AAF83DCF226AULL;
constexpr uint64_t SET_ENTITY_INVINCIBLE    = 0x3BD903475A3C78C9ULL;
constexpr uint64_t SET_ENTITY_VISIBLE       = 0x37B27ED0E86B4B03ULL;
constexpr uint64_t IS_MODEL_VALID           = 0xF848F103C6D37271ULL;
constexpr uint64_t IS_MODEL_A_PED           = 0x292E82253C0F6216ULL;
constexpr uint64_t REQUEST_MODEL            = 0x9DB903CF05D701C5ULL;
constexpr uint64_t HAS_MODEL_LOADED         = 0x622A2E49ED7C4747ULL;
constexpr uint64_t SET_MODEL_NO_LONGER      = 0xD742B065B5269106ULL;
constexpr uint64_t DELETE_PED               = 0x066C9A3A33F10EBFULL;
constexpr uint64_t GET_PED_GROUP_INDEX      = 0x4B18598A0E9D1ECCULL;
constexpr uint64_t SET_PED_AS_GROUP_LEADER  = 0xAB9A0431D587E69FULL;
constexpr uint64_t SET_PED_AS_GROUP_MEMBER  = 0x9A24CE4A60CB7F01ULL;
constexpr uint64_t SET_PED_CONFIG_FLAG      = 0x40BE3B9CE6EC01B3ULL;
} // namespace nat

constexpr size_t kPedChunkSize = 250;
} // namespace

void PedsModule::init(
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

    reg_->register_page({"peds", "root", "menu.peds"});

    reg_->register_item({"peds.bodyguard", "peds", "peds.bodyguard", "peds.bodyguard_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return spawn_as_bodyguard_ ? 1.f : 0.f; },
        [this](float v) { spawn_as_bodyguard_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"peds.bg_invincible", "peds", "peds.bg_invincible", "peds.bg_invincible_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return bodyguard_invincible_ ? 1.f : 0.f; },
        [this](float v) { bodyguard_invincible_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"peds.dismiss_all", "peds", "peds.dismiss_all", "peds.dismiss_all_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { dismiss_spawned_peds(); }, {}, ""});

    if (catalogs_) {
        const auto& cats = catalogs_->ped_categories();
        for (size_t c = 0; c < cats.size(); ++c) {
            const std::string pg_id = "ped_cat_" + std::to_string(c);
            const std::string& cname = cats[c].name;
            reg_->register_page({pg_id, "peds", cname});
            reg_->register_item({"peds.cat_" + std::to_string(c), "peds", cname, "peds.category_desc",
                FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, pg_id});

            const size_t total = cats[c].indices.size();
            if (total <= kPedChunkSize) {
                reg_->register_dynamic_page(pg_id, [this, c, pg_id]() -> std::vector<FeatureItem> {
                    std::vector<FeatureItem> out;
                    const auto& grp = catalogs_->ped_categories()[c];
                    const auto& list = catalogs_->peds();
                    out.reserve(grp.indices.size());
                    for (size_t idx : grp.indices) {
                        if (idx < valid_mask_.size() && valid_mask_[idx] == 1) continue;
                        const auto& p = list[idx];
                        FeatureItem it;
                        it.id = "peds.m_" + std::to_string(idx);
                        it.page_id = pg_id;
                        it.label_key = p.model;
                        it.desc_key = "peds.spawn_item_desc";
                        it.kind = FeatureKind::Action;
                        it.action = [this, p](uint64_t) { spawn_ped_model(p.hash, p.model); };
                        out.push_back(std::move(it));
                    }
                    return out;
                });
            } else {
                const size_t chunks = (total + kPedChunkSize - 1) / kPedChunkSize;
                for (size_t ch = 0; ch < chunks; ++ch) {
                    const size_t start = ch * kPedChunkSize;
                    const size_t end = std::min(total, start + kPedChunkSize);
                    char label[64]{};
                    std::snprintf(label, sizeof(label), "%s [%zu-%zu]", cname.c_str(), start + 1, end);
                    const std::string sub_id = pg_id + "_p" + std::to_string(ch);
                    reg_->register_page({sub_id, pg_id, label});
                    reg_->register_item({"peds.sub_" + sub_id, pg_id, label, "peds.category_desc",
                        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, sub_id});

                    reg_->register_dynamic_page(sub_id, [this, c, start, end, sub_id]() -> std::vector<FeatureItem> {
                        std::vector<FeatureItem> out;
                        const auto& grp = catalogs_->ped_categories()[c];
                        const auto& list = catalogs_->peds();
                        out.reserve(end - start);
                        for (size_t k = start; k < end; ++k) {
                            const size_t idx = grp.indices[k];
                            if (idx < valid_mask_.size() && valid_mask_[idx] == 1) continue;
                            const auto& p = list[idx];
                            FeatureItem it;
                            it.id = "peds.m_" + std::to_string(idx);
                            it.page_id = sub_id;
                            it.label_key = p.model;
                            it.desc_key = "peds.spawn_item_desc";
                            it.kind = FeatureKind::Action;
                            it.action = [this, p](uint64_t) { spawn_ped_model(p.hash, p.model); };
                            out.push_back(std::move(it));
                        }
                        return out;
                    });
                }
            }
        }

        reg_->register_search_provider("peds", [this](std::string_view q, std::vector<FeatureItem>& out, size_t max_add) {
            if (!catalogs_) return;
            size_t added = 0;
            const auto& list = catalogs_->peds();
            for (size_t i = 0; i < list.size() && added < max_add; ++i) {
                if (i < valid_mask_.size() && valid_mask_[i] == 1) continue;
                const auto& p = list[i];
                if (data::contains_ascii_ci(p.model, q)) {
                    FeatureItem it;
                    it.id = "peds.m_" + std::to_string(i);
                    it.page_id = "peds";
                    it.label_key = p.model;
                    it.desc_key = "peds.spawn_item_desc";
                    it.kind = FeatureKind::Action;
                    it.action = [this, p](uint64_t) { spawn_ped_model(p.hash, p.model); };
                    it.dynamic_label = [p]() { return p.category; };
                    out.push_back(std::move(it));
                    ++added;
                }
            }
        });
    }

    if (catalogs_) {
        valid_mask_.assign(catalogs_->peds().size(), 0);
        validate_cursor_ = 0;
    }
}

void PedsModule::on_script_tick(double) {
    if (!inv_ || !catalogs_ || (online_ && online_->is_blocked())) return;
    if (inv_->backend() == rage::InvokeBackend::MockPreview) return;

    if (validate_cursor_ < valid_mask_.size()) {
        const auto& list = catalogs_->peds();
        const size_t end = std::min(validate_cursor_ + 40, valid_mask_.size());
        for (; validate_cursor_ < end; ++validate_cursor_) {
            const uint64_t mh = list[validate_cursor_].hash;
            rage::NativeCallContext vc{};
            vc.push_u64(mh);
            const bool is_valid = inv_->invoke_guarded(nat::IS_MODEL_VALID, vc) && vc.result_bool();
            bool is_ped = false;
            if (is_valid) {
                rage::NativeCallContext pc{};
                pc.push_u64(mh);
                is_ped = inv_->invoke_guarded(nat::IS_MODEL_A_PED, pc) && pc.result_bool();
            }
            valid_mask_[validate_cursor_] = (is_valid && is_ped) ? 2 : 1;
        }
    }
}

void PedsModule::spawn_ped_model(uint64_t model_hash, const std::string& label) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("spawn_ped", [this, model_hash, label]() {
        if (inv_->backend() != rage::InvokeBackend::MockPreview) {
            rage::NativeCallContext vc{};
            vc.push_u64(model_hash);
            const bool valid_m = inv_->invoke_guarded(nat::IS_MODEL_VALID, vc) && vc.result_bool();
            rage::NativeCallContext ipc{};
            ipc.push_u64(model_hash);
            const bool is_ped = valid_m && inv_->invoke_guarded(nat::IS_MODEL_A_PED, ipc) && ipc.result_bool();
            if (!is_ped) {
                NVI_LOG_WARN("PedSpawn: rejected non-ped/wardrobe-only model 0x%llX (%s)",
                             static_cast<unsigned long long>(model_hash), label.c_str());
                if (ui_) ui_->push_toast(i18n::tr("menu.peds"), label + " [Not a ped model]", render::ToastSeverity::Warn);
                return;
            }
            rage::NativeCallContext rm{};
            rm.push_u64(model_hash);
            rm.push_bool(true);
            inv_->invoke_guarded(nat::REQUEST_MODEL, rm);
            for (int t = 0; t < 80; ++t) {
                rage::NativeCallContext hl{};
                hl.push_u64(model_hash);
                if (inv_->invoke_guarded(nat::HAS_MODEL_LOADED, hl) && hl.result_bool()) break;
                fibers_->yield_ms(25);
            }
        }

        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto player_ped = pc.result_handle();
        if (!player_ped.valid()) return;

        rage::NativeCallContext gc{};
        gc.push_handle(player_ped);
        gc.push_bool(true);
        if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
        rage::Vec3 pos = gc.result_vec3_packed();

        float heading = 0.0f;
        rage::NativeCallContext hc{};
        hc.push_handle(player_ped);
        if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, hc)) heading = hc.result_f32();

        pos.x += -std::sin(heading) * 2.5f;
        pos.y += std::cos(heading) * 2.5f;

        rage::EntityHandle spawned{};
        if (!inv_->spawn_ped(model_hash, pos, heading + 3.14159f, spawned) || !spawned.valid()) {
            NVI_LOG_WARN("PedSpawn: spawn_ped failed for 0x%llX (%s)",
                         static_cast<unsigned long long>(model_hash), label.c_str());
            if (ui_) ui_->push_toast(i18n::tr("menu.peds"), label + " [ERR]", render::ToastSeverity::Error);
            return;
        }
        // Async-created 1.0.2.1 peds start hidden until explicitly shown
        {
            rage::NativeCallContext vis{};
            vis.push_handle(spawned);
            vis.push_bool(true);
            vis.push_bool(false);
            inv_->invoke_guarded(nat::SET_ENTITY_VISIBLE, vis);
        }
        {
            rage::NativeCallContext rel{};
            rel.push_u64(model_hash);
            inv_->invoke_guarded(nat::SET_MODEL_NO_LONGER, rel);
        }
        spawned_peds_.push_back(spawned);

        if (bodyguard_invincible_) {
            rage::NativeCallContext invc{};
            invc.push_handle(spawned);
            invc.push_bool(true);
            inv_->invoke_guarded(nat::SET_ENTITY_INVINCIBLE, invc);
        }

        if (spawn_as_bodyguard_) {
            rage::NativeCallContext gp{};
            gp.push_handle(player_ped);
            if (inv_->invoke_guarded(nat::GET_PED_GROUP_INDEX, gp)) {
                const auto grp = gp.result_handle();
                if (grp.valid()) {
                    rage::NativeCallContext ld{};
                    ld.push_handle(player_ped);
                    ld.push_handle(grp);
                    ld.push_bool(false);
                    inv_->invoke_guarded(nat::SET_PED_AS_GROUP_LEADER, ld);

                    rage::NativeCallContext mb{};
                    mb.push_handle(spawned);
                    mb.push_handle(grp);
                    inv_->invoke_guarded(nat::SET_PED_AS_GROUP_MEMBER, mb);
                }
            }
            rage::NativeCallContext cf{};
            cf.push_handle(spawned);
            cf.push_i32(222); // NeverLeavesGroup
            cf.push_bool(true);
            inv_->invoke_guarded(nat::SET_PED_CONFIG_FLAG, cf);
        }

        if (ui_) ui_->push_toast(i18n::tr("menu.peds"), label, render::ToastSeverity::Success);
    });
}

void PedsModule::dismiss_spawned_peds() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("dismiss_peds", [this]() {
        for (const auto& h : spawned_peds_) {
            if (!h.valid()) continue;
            rage::NativeCallContext ex{};
            ex.push_handle(h);
            if (inv_->invoke_guarded(nat::DOES_ENTITY_EXIST, ex) && ex.result_bool()) {
                rage::NativeCallContext dp{};
                dp.push_handle(h);
                inv_->invoke_guarded(nat::DELETE_PED, dp);
            }
        }
        spawned_peds_.clear();
        if (ui_) ui_->push_toast(i18n::tr("menu.peds"), i18n::tr("peds.dismiss_all"), render::ToastSeverity::Info);
    });
}

} // namespace nvi::modules
