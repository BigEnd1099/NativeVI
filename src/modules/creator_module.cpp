// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/creator_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include "data/catalog_search.hpp"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t DOES_ENTITY_EXIST        = 0xD1F0E9882BD42914ULL;
constexpr uint64_t GET_ENTITY_COORDS        = 0x6C660BB25792A0F9ULL;
constexpr uint64_t GET_ENTITY_HEADING       = 0x91D0AAF83DCF226AULL;
constexpr uint64_t SET_ENTITY_COORDS_NO_OFF = 0x53E25C7ADC65CCAEULL;
constexpr uint64_t SET_ENTITY_HEADING       = 0xBA3B9AE430D463F9ULL;
constexpr uint64_t SET_ENTITY_ROTATION      = 0x0121BBE16337CEB2ULL;
constexpr uint64_t FREEZE_ENTITY_POSITION   = 0x294E68AB82610485ULL;
constexpr uint64_t SET_ENTITY_COLLISION     = 0xF6BAC47309907DF6ULL;
constexpr uint64_t DELETE_OBJECT            = 0x78DD3D9C6CE6EBD9ULL;
constexpr uint64_t CREATE_CAMERA            = 0x15B993B9A8320786ULL;
constexpr uint64_t SET_CAM_COORD            = 0x611B6219061182BEULL;
constexpr uint64_t SET_CAM_ROT              = 0xF52878E69C20597EULL;
constexpr uint64_t SET_CAM_FOV              = 0x77262BD6D89991A6ULL;
constexpr uint64_t RENDER_SCRIPT_CAMS       = 0x1B6BD1B0CCD7EE98ULL;
constexpr uint64_t DESTROY_CAM              = 0x2802AEBAB1981F49ULL;
constexpr uint64_t GET_GAMEPLAY_CAM_COORD   = 0xF467A691A6ACDFDFULL;
constexpr uint64_t GET_GAMEPLAY_CAM_ROT     = 0xA7D6A859FDAD2D4AULL;
} // namespace nat

constexpr uint32_t kDefaultScriptedCam = 0x397ED48CU;
constexpr size_t kPropChunkSize = 250;
constexpr size_t kMaxUndoHistory = 200;
} // namespace

void CreatorModule::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    core::OnlineGuard* online,
    input::InputManager* input,
    render::LinearUI* ui,
    const data::CatalogLoader* catalogs) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;
    input_ = input;
    ui_ = ui;
    catalogs_ = catalogs;

    reg_->register_page({"creator", "root", "menu.creator"});
    reg_->register_page({"creator_props", "creator", "creator.props_sub"});
    reg_->register_page({"creator_inspector", "creator", "creator.inspector_sub"});

    reg_->register_item({"creator.freecam", "creator", "creator.freecam", "creator.freecam_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return freecam_active_ ? 1.f : 0.f; },
        [this](float v) {
            const bool next = v > 0.5f;
            if (next != freecam_active_) toggle_freecam();
        }, {}, {}, ""});

    reg_->register_item({"creator.cam_speed", "creator", "creator.cam_speed", "creator.cam_speed_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 2.f, 100.f, 2.f, "%.0f m/s",
        [this]() { return cam_speed_; },
        [this](float v) { cam_speed_ = std::clamp(v, 2.f, 100.f); }, {}, {}, ""});

    reg_->register_item({"creator.cam_fov", "creator", "creator.cam_fov", "creator.cam_fov_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 20.f, 110.f, 2.5f, "%.0f deg",
        [this]() { return cam_fov_; },
        [this](float v) { cam_fov_ = std::clamp(v, 20.f, 110.f); }, {}, {}, ""});

    reg_->register_item({"creator.cursor_inspector", "creator", "creator.cursor_inspector", "creator.cursor_inspector_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return cursor_inspector_ ? 1.f : 0.f; },
        [this](float v) { cursor_inspector_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"creator.props_sub", "creator", "creator.props_sub", "creator.props_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "creator_props"});

    reg_->register_item({"creator.inspector_sub", "creator", "creator.inspector_sub", "creator.inspector_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "creator_inspector"});

    reg_->register_item({"creator.undo", "creator", "creator.undo", "creator.undo_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { undo_last(); }, {}, ""});

    reg_->register_item({"creator.clear_all", "creator", "creator.clear_all", "creator.clear_all_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { clear_all_props(); }, {}, ""});

    reg_->register_item({"creator.save_map", "creator", "creator.save_map", "creator.save_map_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { save_map(map_name_buf_); }, {}, ""});

    reg_->register_item({"creator.load_map", "creator", "creator.load_map", "creator.load_map_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { load_map(map_name_buf_); }, {}, ""});

    // Inspector page controls for selected prop
    reg_->register_item({"creator.selected_info", "creator_inspector", "creator.selected_info", "creator.selected_info_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "",
        {}, {}, {}, [this]() -> std::string {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return "None";
            return placed_[static_cast<size_t>(selected_idx_)].model;
        }, ""});

    reg_->register_item({"creator.selected_idx", "creator_inspector", "creator.selected_idx", "creator.selected_idx_desc",
        FeatureKind::IntSlider, FeatureFlag::None, 0.f, 199.f, 1.f, "#%d",
        [this]() {
            std::lock_guard lock(props_mu_);
            return static_cast<float>(std::max(0, selected_idx_));
        },
        [this](float v) {
            std::lock_guard lock(props_mu_);
            if (placed_.empty()) { selected_idx_ = -1; return; }
            selected_idx_ = std::clamp(static_cast<int>(std::lround(v)), 0, static_cast<int>(placed_.size()) - 1);
        }, {}, {}, ""});

    reg_->register_item({"creator.nudge_step", "creator_inspector", "creator.nudge_step", "creator.nudge_step_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 0.1f, 5.0f, 0.1f, "%.1f m",
        [this]() { return nudge_step_; },
        [this](float v) { nudge_step_ = std::clamp(v, 0.1f, 5.0f); }, {}, {}, ""});

    reg_->register_item({"creator.move_x", "creator_inspector", "creator.move_x", "creator.move_x_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -10000.f, 10000.f, 0.5f, "%.2f",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 0.f;
            return placed_[static_cast<size_t>(selected_idx_)].pos.x;
        },
        [this](float v) {
            float dx = 0.f;
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                const float cur = placed_[static_cast<size_t>(selected_idx_)].pos.x;
                const float dir = (v > cur) ? 1.f : ((v < cur) ? -1.f : 0.f);
                dx = dir * nudge_step_;
            }
            if (dx != 0.f) nudge_selected(dx, 0.f, 0.f, 0.f);
        }, {}, {}, ""});

    reg_->register_item({"creator.move_y", "creator_inspector", "creator.move_y", "creator.move_y_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -10000.f, 10000.f, 0.5f, "%.2f",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 0.f;
            return placed_[static_cast<size_t>(selected_idx_)].pos.y;
        },
        [this](float v) {
            float dy = 0.f;
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                const float cur = placed_[static_cast<size_t>(selected_idx_)].pos.y;
                const float dir = (v > cur) ? 1.f : ((v < cur) ? -1.f : 0.f);
                dy = dir * nudge_step_;
            }
            if (dy != 0.f) nudge_selected(0.f, dy, 0.f, 0.f);
        }, {}, {}, ""});

    reg_->register_item({"creator.move_z", "creator_inspector", "creator.move_z", "creator.move_z_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -1000.f, 5000.f, 0.5f, "%.2f",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 0.f;
            return placed_[static_cast<size_t>(selected_idx_)].pos.z;
        },
        [this](float v) {
            float dz = 0.f;
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                const float cur = placed_[static_cast<size_t>(selected_idx_)].pos.z;
                const float dir = (v > cur) ? 1.f : ((v < cur) ? -1.f : 0.f);
                dz = dir * nudge_step_;
            }
            if (dz != 0.f) nudge_selected(0.f, 0.f, dz, 0.f);
        }, {}, {}, ""});

    reg_->register_item({"creator.rotate_pitch", "creator_inspector", "creator.rotate_pitch", "creator.rotate_pitch_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -180.f, 180.f, 5.f, "%.0f deg",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 0.f;
            return placed_[static_cast<size_t>(selected_idx_)].pitch_deg;
        },
        [this](float v) {
            PlacedProp snap{};
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                placed_[static_cast<size_t>(selected_idx_)].pitch_deg = std::clamp(v, -180.f, 180.f);
                snap = placed_[static_cast<size_t>(selected_idx_)];
            }
            apply_prop_transform(snap);
        }, {}, {}, ""});

    reg_->register_item({"creator.rotate_roll", "creator_inspector", "creator.rotate_roll", "creator.rotate_roll_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -180.f, 180.f, 5.f, "%.0f deg",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 0.f;
            return placed_[static_cast<size_t>(selected_idx_)].roll_deg;
        },
        [this](float v) {
            PlacedProp snap{};
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                placed_[static_cast<size_t>(selected_idx_)].roll_deg = std::clamp(v, -180.f, 180.f);
                snap = placed_[static_cast<size_t>(selected_idx_)];
            }
            apply_prop_transform(snap);
        }, {}, {}, ""});

    reg_->register_item({"creator.rotate_yaw", "creator_inspector", "creator.rotate_yaw", "creator.rotate_yaw_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, -360.f, 360.f, 5.f, "%.0f deg",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 0.f;
            return placed_[static_cast<size_t>(selected_idx_)].heading_deg;
        },
        [this](float v) {
            PlacedProp snap{};
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                placed_[static_cast<size_t>(selected_idx_)].heading_deg = std::fmod(v, 360.0f);
                snap = placed_[static_cast<size_t>(selected_idx_)];
            }
            apply_prop_transform(snap);
        }, {}, {}, ""});

    reg_->register_item({"creator.freeze_prop", "creator_inspector", "creator.freeze_prop", "creator.freeze_prop_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 0.f;
            return placed_[static_cast<size_t>(selected_idx_)].frozen ? 1.f : 0.f;
        },
        [this](float v) {
            PlacedProp snap{};
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                placed_[static_cast<size_t>(selected_idx_)].frozen = v > 0.5f;
                snap = placed_[static_cast<size_t>(selected_idx_)];
            }
            apply_prop_transform(snap);
        }, {}, {}, ""});

    reg_->register_item({"creator.collision_prop", "creator_inspector", "creator.collision_prop", "creator.collision_prop_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() {
            std::lock_guard lock(props_mu_);
            if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return 1.f;
            return placed_[static_cast<size_t>(selected_idx_)].collision ? 1.f : 0.f;
        },
        [this](float v) {
            PlacedProp snap{};
            {
                std::lock_guard lock(props_mu_);
                if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
                placed_[static_cast<size_t>(selected_idx_)].collision = v > 0.5f;
                snap = placed_[static_cast<size_t>(selected_idx_)];
            }
            apply_prop_transform(snap);
        }, {}, {}, ""});

    reg_->register_item({"creator.duplicate_prop", "creator_inspector", "creator.duplicate_prop", "creator.duplicate_prop_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { duplicate_selected(); }, {}, ""});

    reg_->register_item({"creator.delete_prop", "creator_inspector", "creator.delete_prop", "creator.delete_prop_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { delete_selected(); }, {}, ""});

    // Dynamic 15k+ Props browser paginated cleanly by category
    if (catalogs_) {
        const auto& cats = catalogs_->prop_categories();
        for (size_t c = 0; c < cats.size(); ++c) {
            const std::string pg_id = "prop_cat_" + std::to_string(c);
            const std::string& cname = cats[c].name;
            reg_->register_page({pg_id, "creator_props", cname});
            reg_->register_item({"creator.pcat_" + std::to_string(c), "creator_props", cname, "creator.prop_cat_desc",
                FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, pg_id});

            const size_t total = cats[c].indices.size();
            if (total <= kPropChunkSize) {
                reg_->register_dynamic_page(pg_id, [this, c, pg_id]() -> std::vector<FeatureItem> {
                    std::vector<FeatureItem> out;
                    const auto& grp = catalogs_->prop_categories()[c];
                    const auto& list = catalogs_->props();
                    out.reserve(grp.indices.size());
                    for (size_t idx : grp.indices) {
                        const auto& pr = list[idx];
                        FeatureItem it;
                        it.id = "creator.pr_" + std::to_string(idx);
                        it.page_id = pg_id;
                        it.label_key = pr.model;
                        it.desc_key = "creator.spawn_prop_desc";
                        it.kind = FeatureKind::Action;
                        it.action = [this, pr](uint64_t) { spawn_prop(pr.hash, pr.model); };
                        out.push_back(std::move(it));
                    }
                    return out;
                });
            } else {
                const size_t chunks = (total + kPropChunkSize - 1) / kPropChunkSize;
                for (size_t ch = 0; ch < chunks; ++ch) {
                    const size_t start = ch * kPropChunkSize;
                    const size_t end = std::min(total, start + kPropChunkSize);
                    char label[64]{};
                    std::snprintf(label, sizeof(label), "%s [%zu-%zu]", cname.c_str(), start + 1, end);
                    const std::string sub_id = pg_id + "_p" + std::to_string(ch);
                    reg_->register_page({sub_id, pg_id, label});
                    reg_->register_item({"creator.psub_" + sub_id, pg_id, label, "creator.prop_cat_desc",
                        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, sub_id});

                    reg_->register_dynamic_page(sub_id, [this, c, start, end, sub_id]() -> std::vector<FeatureItem> {
                        std::vector<FeatureItem> out;
                        const auto& grp = catalogs_->prop_categories()[c];
                        const auto& list = catalogs_->props();
                        out.reserve(end - start);
                        for (size_t k = start; k < end; ++k) {
                            const size_t idx = grp.indices[k];
                            const auto& pr = list[idx];
                            FeatureItem it;
                            it.id = "creator.pr_" + std::to_string(idx);
                            it.page_id = sub_id;
                            it.label_key = pr.model;
                            it.desc_key = "creator.spawn_prop_desc";
                            it.kind = FeatureKind::Action;
                            it.action = [this, pr](uint64_t) { spawn_prop(pr.hash, pr.model); };
                            out.push_back(std::move(it));
                        }
                        return out;
                    });
                }
            }
        }

        reg_->register_search_provider("props", [this](std::string_view q, std::vector<FeatureItem>& out, size_t max_add) {
            if (!catalogs_) return;
            size_t added = 0;
            const auto& list = catalogs_->props();
            for (size_t i = 0; i < list.size() && added < max_add; ++i) {
                const auto& pr = list[i];
                if (data::contains_ascii_ci(pr.model, q)) {
                    FeatureItem it;
                    it.id = "creator.pr_" + std::to_string(i);
                    it.page_id = "creator_props";
                    it.label_key = pr.model;
                    it.desc_key = "creator.spawn_prop_desc";
                    it.kind = FeatureKind::Action;
                    it.action = [this, pr](uint64_t) { spawn_prop(pr.hash, pr.model); };
                    it.dynamic_label = [pr]() { return pr.category; };
                    out.push_back(std::move(it));
                    ++added;
                }
            }
        });
    }
}

uint32_t CreatorModule::placed_count() const noexcept {
    std::lock_guard lock(props_mu_);
    return static_cast<uint32_t>(placed_.size());
}

void CreatorModule::toggle_freecam() {
    freecam_active_ = !freecam_active_;
    freecam_dirty_ = true;
    if (ui_) {
        ui_->push_toast("FreeCam", freecam_active_ ? "ON" : "OFF", render::ToastSeverity::Info);
    }
}

void CreatorModule::spawn_prop(uint64_t model_hash, const std::string& model) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("spawn_prop", [this, model_hash, model]() {
        rage::Vec3 spawn_pos{};
        float heading_deg = 0.0f;
        if (freecam_active_) {
            spawn_pos.x = cam_pos_.x - std::sin(cam_yaw_) * 6.0f;
            spawn_pos.y = cam_pos_.y + std::cos(cam_yaw_) * 6.0f;
            spawn_pos.z = cam_pos_.z;
            heading_deg = cam_yaw_ * 57.29578f;
        } else {
            rage::NativeCallContext pc{};
            if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
            const auto ped = pc.result_handle();
            if (!ped.valid()) return;
            rage::NativeCallContext gc{};
            gc.push_handle(ped);
            gc.push_bool(true);
            if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
            spawn_pos = gc.result_vec3_packed();
            float h = 0.0f;
            rage::NativeCallContext hc{};
            hc.push_handle(ped);
            if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, hc)) h = hc.result_f32();
            spawn_pos.x += -std::sin(h) * 4.0f;
            spawn_pos.y += std::cos(h) * 4.0f;
            heading_deg = h * 57.29578f;
        }

        rage::EntityHandle obj{};
        if (!inv_->spawn_object(model_hash, spawn_pos, obj) || !obj.valid()) {
            if (ui_) ui_->push_toast(i18n::tr("menu.creator"), model + " [ERR]", render::ToastSeverity::Error);
            return;
        }
        PlacedProp pp;
        pp.model = model;
        pp.model_hash = model_hash;
        pp.handle = obj;
        pp.pos = spawn_pos;
        pp.heading_deg = heading_deg;
        pp.frozen = true;
        pp.collision = true;
        apply_prop_transform(pp);
        {
            std::lock_guard lock(props_mu_);
            if (placed_.size() >= kMaxUndoHistory) {
                placed_.erase(placed_.begin());
            }
            placed_.push_back(std::move(pp));
            selected_idx_ = static_cast<int>(placed_.size()) - 1;
        }
        if (ui_) ui_->push_toast(i18n::tr("menu.creator"), model, render::ToastSeverity::Success);
    });
}

void CreatorModule::apply_prop_transform(const PlacedProp& p) {
    if (!fibers_ || !p.handle.valid() || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("prop_xform", [this, p]() {
        rage::NativeCallContext ex{};
        ex.push_handle(p.handle);
        if (!inv_->invoke_guarded(nat::DOES_ENTITY_EXIST, ex) || !ex.result_bool()) return;

        rage::NativeCallContext sc{};
        sc.push_handle(p.handle);
        sc.push_vec3_packed(p.pos);
        sc.push_bool(false);
        sc.push_bool(false);
        sc.push_bool(false);
        sc.push_f32(0.0f);
        inv_->invoke_guarded(nat::SET_ENTITY_COORDS_NO_OFF, sc);

        constexpr float kDeg2Rad = 0.0174532925f;
        rage::NativeCallContext sr{};
        sr.push_handle(p.handle);
        sr.push_vec3_packed(rage::Vec3{p.pitch_deg * kDeg2Rad, p.roll_deg * kDeg2Rad, p.heading_deg * kDeg2Rad});
        sr.push_i32(2);
        sr.push_bool(true);
        inv_->invoke_guarded(nat::SET_ENTITY_ROTATION, sr);

        rage::NativeCallContext fr{};
        fr.push_handle(p.handle);
        fr.push_bool(p.frozen);
        inv_->invoke_guarded(nat::FREEZE_ENTITY_POSITION, fr);

        rage::NativeCallContext co{};
        co.push_handle(p.handle);
        co.push_bool(p.collision);
        co.push_bool(true);
        inv_->invoke_guarded(nat::SET_ENTITY_COLLISION, co);
    });
}

void CreatorModule::nudge_selected(float dx, float dy, float dz, float d_heading_deg) {
    PlacedProp snap{};
    {
        std::lock_guard lock(props_mu_);
        if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
        auto& p = placed_[static_cast<size_t>(selected_idx_)];
        p.pos.x += dx;
        p.pos.y += dy;
        p.pos.z += dz;
        p.heading_deg = std::fmod(p.heading_deg + d_heading_deg, 360.0f);
        snap = p;
    }
    apply_prop_transform(snap);
}

void CreatorModule::select_external_entity(rage::EntityHandle handle, const std::string& model_name, rage::Vec3 pos) {
    if (!handle.valid()) return;
    {
        std::lock_guard lock(props_mu_);
        for (size_t i = 0; i < placed_.size(); ++i) {
            if (placed_[i].handle == handle) {
                selected_idx_ = static_cast<int>(i);
                cursor_inspector_ = true;
                return;
            }
        }
        PlacedProp p;
        p.model = model_name.empty() ? "entity" : model_name;
        p.model_hash = hash::joaat32(p.model);
        p.handle = handle;
        p.pos = pos;
        p.frozen = false;
        p.collision = true;
        placed_.push_back(std::move(p));
        selected_idx_ = static_cast<int>(placed_.size()) - 1;
    }
    cursor_inspector_ = true;
    if (ui_) {
        ui_->push_toast(i18n::tr("menu.creator"), "6-DOF: " + model_name, render::ToastSeverity::Info);
    }
}

void CreatorModule::duplicate_selected() {
    PlacedProp p{};
    {
        std::lock_guard lock(props_mu_);
        if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
        p = placed_[static_cast<size_t>(selected_idx_)];
    }
    spawn_prop(p.model_hash, p.model);
}

void CreatorModule::delete_selected() {
    rage::EntityHandle h{};
    {
        std::lock_guard lock(props_mu_);
        if (selected_idx_ < 0 || selected_idx_ >= static_cast<int>(placed_.size())) return;
        h = placed_[static_cast<size_t>(selected_idx_)].handle;
        placed_.erase(placed_.begin() + selected_idx_);
        selected_idx_ = placed_.empty() ? -1 : std::min(selected_idx_, static_cast<int>(placed_.size()) - 1);
    }
    if (fibers_ && h.valid()) {
        fibers_->spawn_job("del_prop", [this, h]() {
            rage::NativeCallContext d{};
            d.push_handle(h);
            inv_->invoke_guarded(nat::DELETE_OBJECT, d);
        });
    }
}

void CreatorModule::undo_last() {
    {
        std::lock_guard lock(props_mu_);
        if (placed_.empty()) return;
        selected_idx_ = static_cast<int>(placed_.size()) - 1;
    }
    delete_selected();
}

void CreatorModule::clear_all_props() {
    if (!fibers_) return;
    std::vector<PlacedProp> copy;
    {
        std::lock_guard lock(props_mu_);
        copy = std::move(placed_);
        placed_.clear();
        selected_idx_ = -1;
    }
    fibers_->spawn_job("clear_props", [this, copy = std::move(copy)]() {
        for (const auto& p : copy) {
            if (!p.handle.valid()) continue;
            rage::NativeCallContext d{};
            d.push_handle(p.handle);
            inv_->invoke_guarded(nat::DELETE_OBJECT, d);
        }
        if (ui_) ui_->push_toast(i18n::tr("menu.creator"), i18n::tr("creator.clear_all"), render::ToastSeverity::Info);
    });
}

void CreatorModule::save_map(const std::string& name) {
    const std::string safe_name = name.empty() ? std::string("autosave") : name;
    const auto maps_dir = paths::user_data_root() / L"maps";
    std::error_code ec;
    std::filesystem::create_directories(maps_dir, ec);

    std::vector<PlacedProp> snap;
    {
        std::lock_guard lock(props_mu_);
        snap = placed_;
    }

    json::Array arr;
    for (const auto& p : snap) {
        json::Object o;
        o["model"] = json::Value(p.model);
        o["x"] = json::Value(static_cast<double>(p.pos.x));
        o["y"] = json::Value(static_cast<double>(p.pos.y));
        o["z"] = json::Value(static_cast<double>(p.pos.z));
        o["pitch"] = json::Value(static_cast<double>(p.pitch_deg));
        o["roll"] = json::Value(static_cast<double>(p.roll_deg));
        o["heading"] = json::Value(static_cast<double>(p.heading_deg));
        o["frozen"] = json::Value(p.frozen);
        o["collision"] = json::Value(p.collision);
        arr.emplace_back(std::move(o));
    }
    const std::wstring wname = paths::to_wide(safe_name);
    json::write_file(maps_dir / (wname + L".nvi.json"), json::Value(std::move(arr)));

    std::ofstream xml(maps_dir / (wname + L".imz.xml"), std::ios::binary | std::ios::trunc);
    if (xml) {
        xml << "<IMZMap version=\"1\">\n";
        for (const auto& p : snap) {
            xml << "  <Placement model=\"" << p.model << "\" x=\"" << p.pos.x
                << "\" y=\"" << p.pos.y << "\" z=\"" << p.pos.z
                << "\" pitch=\"" << p.pitch_deg << "\" roll=\"" << p.roll_deg
                << "\" heading=\"" << p.heading_deg << "\" frozen=\"" << (p.frozen ? "1" : "0") << "\" />\n";
        }
        xml << "</IMZMap>\n";
    }

    if (ui_) ui_->push_toast(i18n::tr("menu.creator"), "Saved " + safe_name + " (.nvi.json + .imz.xml)", render::ToastSeverity::Success);
}

void CreatorModule::load_map(const std::string& name) {
    const std::string safe_name = name.empty() ? std::string("autosave") : name;
    const auto path = paths::user_data_root() / L"maps" / (paths::to_wide(safe_name) + L".nvi.json");
    auto doc = json::parse_file(path);
    if (!doc || !doc->is_array()) {
        if (ui_) ui_->push_toast(i18n::tr("menu.creator"), "Map not found: " + safe_name, render::ToastSeverity::Warn);
        return;
    }
    for (const auto& entry : doc->as_array()) {
        if (!entry.is_object()) continue;
        const std::string model = entry.get_string("model", "");
        if (model.empty()) continue;
        const uint64_t h = hash::murmur3_model64(model);
        auto num_field = [](const json::Value& obj, const char* key, double def = 0.0) -> float {
            const auto* f = obj.find(key);
            return static_cast<float>(f ? f->as_number(def) : def);
        };
        PlacedProp pp;
        pp.model = model;
        pp.model_hash = h;
        pp.pos = rage::Vec3{num_field(entry, "x"), num_field(entry, "y"), num_field(entry, "z")};
        pp.pitch_deg = num_field(entry, "pitch");
        pp.roll_deg = num_field(entry, "roll");
        pp.heading_deg = num_field(entry, "heading");
        pp.frozen = entry.get_bool("frozen", true);
        pp.collision = entry.get_bool("collision", true);

        if (fibers_) {
            fibers_->spawn_job("load_map_prop", [this, pp]() mutable {
                rage::EntityHandle obj{};
                if (inv_->spawn_object(pp.model_hash, pp.pos, obj) && obj.valid()) {
                    pp.handle = obj;
                    apply_prop_transform(pp);
                    std::lock_guard lock(props_mu_);
                    placed_.push_back(std::move(pp));
                    selected_idx_ = static_cast<int>(placed_.size()) - 1;
                }
            });
        }
    }
    if (ui_) ui_->push_toast(i18n::tr("menu.creator"), "Loaded " + safe_name + ".nvi.json", render::ToastSeverity::Success);
}

void CreatorModule::draw_spooner_inspector(uint32_t screen_w, uint32_t screen_h, float scale) {
    if (!cursor_inspector_) return;

    const float dpi = std::clamp(static_cast<float>(screen_h) / 1080.0f, 0.92f, 2.0f) * std::clamp(scale, 0.80f, 1.50f);
    const float w = 360.0f * dpi;
    const float h = std::min(580.0f * dpi, static_cast<float>(screen_h) - 48.0f * dpi);
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(screen_w) - w - 24.0f * dpi, 24.0f * dpi), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.055f, 0.071f, 0.96f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.137f, 0.145f, 0.165f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.078f, 0.082f, 0.102f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.15f, 0.19f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.369f, 0.416f, 0.824f, 0.75f));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.369f, 0.416f, 0.824f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.369f, 0.416f, 0.824f, 0.55f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 3.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);

    bool open_win = true;
    if (ImGui::Begin("SPOONER 6-DOF INSPECTOR##nvi", &open_win,
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        std::vector<PlacedProp> snap;
        int cur_sel = -1;
        {
            std::lock_guard lock(props_mu_);
            snap = placed_;
            cur_sel = selected_idx_;
        }

        ImGui::Text("Placed Entities: %zu", snap.size());
        ImGui::BeginChild("##prop_list", ImVec2(-1.0f, 140.0f * dpi), ImGuiChildFlags_Borders);
        for (int i = 0; i < static_cast<int>(snap.size()); ++i) {
            char row[96]{};
            std::snprintf(row, sizeof(row), "#%d  %s", i, snap[static_cast<size_t>(i)].model.c_str());
            if (ImGui::Selectable(row, i == cur_sel)) {
                std::lock_guard lock(props_mu_);
                selected_idx_ = i;
                cur_sel = i;
            }
        }
        ImGui::EndChild();

        ImGui::Spacing();
        if (cur_sel >= 0 && cur_sel < static_cast<int>(snap.size())) {
            PlacedProp edit = snap[static_cast<size_t>(cur_sel)];
            bool changed = false;
            changed |= ImGui::DragFloat("Pos X", &edit.pos.x, 0.1f, -10000.f, 10000.f, "%.2f");
            changed |= ImGui::DragFloat("Pos Y", &edit.pos.y, 0.1f, -10000.f, 10000.f, "%.2f");
            changed |= ImGui::DragFloat("Pos Z", &edit.pos.z, 0.1f, -1000.f, 5000.f, "%.2f");
            changed |= ImGui::DragFloat("Pitch", &edit.pitch_deg, 1.0f, -180.f, 180.f, "%.1f deg");
            changed |= ImGui::DragFloat("Roll", &edit.roll_deg, 1.0f, -180.f, 180.f, "%.1f deg");
            changed |= ImGui::DragFloat("Yaw", &edit.heading_deg, 1.0f, -360.f, 360.f, "%.1f deg");
            changed |= ImGui::Checkbox("Frozen", &edit.frozen);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("Collision", &edit.collision);

            if (changed) {
                {
                    std::lock_guard lock(props_mu_);
                    if (cur_sel < static_cast<int>(placed_.size())) {
                        placed_[static_cast<size_t>(cur_sel)] = edit;
                    }
                }
                apply_prop_transform(edit);
            }
            if (ImGui::Button("Duplicate")) duplicate_selected();
            ImGui::SameLine();
            if (ImGui::Button("Delete")) delete_selected();
            ImGui::SameLine();
            if (ImGui::Button("Undo")) undo_last();
        } else {
            ImGui::TextDisabled("Spawn a prop in Creator -> Spawn Props.");
        }

        ImGui::Separator();
        ImGui::InputText("Map Name", map_name_buf_, sizeof(map_name_buf_));
        if (ImGui::Button("Save Map")) save_map(map_name_buf_);
        ImGui::SameLine();
        if (ImGui::Button("Load Map")) load_map(map_name_buf_);
    }
    ImGui::End();
    if (!open_win) cursor_inspector_ = false;

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(7);
}

void CreatorModule::on_script_tick(double dt_seconds) {
    if (!inv_ || (online_ && online_->is_blocked())) return;
    if (!freecam_active_) {
        if (freecam_dirty_ && cam_handle_ >= 0) {
            rage::NativeCallContext rc{};
            rc.push_bool(false);
            rc.push_bool(false);
            rc.push_i32(0);
            rc.push_bool(true);
            rc.push_bool(true);
            rc.push_i32(0);
            inv_->invoke_guarded(nat::RENDER_SCRIPT_CAMS, rc);

            rage::NativeCallContext dc{};
            dc.push_i32(cam_handle_);
            dc.push_bool(false);
            inv_->invoke_guarded(nat::DESTROY_CAM, dc);
            cam_handle_ = -1;
            freecam_dirty_ = false;
        }
        return;
    }

    if (cam_handle_ < 0) {
        rage::NativeCallContext cc{};
        cc.push_u32(kDefaultScriptedCam);
        cc.push_bool(true);
        if (inv_->invoke_guarded(nat::CREATE_CAMERA, cc)) {
            cam_handle_ = cc.result_i32();
        }
        rage::NativeCallContext gc{};
        if (inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_COORD, gc)) {
            cam_pos_ = gc.result_vec3_packed();
        }
        rage::NativeCallContext gr{};
        gr.push_i32(2);
        if (inv_->invoke_guarded(nat::GET_GAMEPLAY_CAM_ROT, gr)) {
            const auto r = gr.result_vec3_packed();
            cam_pitch_ = r.x;
            cam_yaw_ = r.z;
        }
        rage::NativeCallContext rc{};
        rc.push_bool(true);
        rc.push_bool(false);
        rc.push_i32(0);
        rc.push_bool(true);
        rc.push_bool(true);
        rc.push_i32(0);
        inv_->invoke_guarded(nat::RENDER_SCRIPT_CAMS, rc);
        freecam_dirty_ = true;
    }

    float fwd = 0.f, right = 0.f, up = 0.f;
    float mult = 1.f;
    if (input_) {
        if (input_->is_key_down('W')) fwd += 1.f;
        if (input_->is_key_down('S')) fwd -= 1.f;
        if (input_->is_key_down('D')) right += 1.f;
        if (input_->is_key_down('A')) right -= 1.f;
        if (input_->is_key_down(VK_SPACE) || input_->is_key_down('E')) up += 1.f;
        if (input_->is_key_down('C') || input_->is_key_down('Q')) up -= 1.f;
        if (input_->is_key_down(VK_SHIFT)) mult = 3.f;
        else if (input_->is_key_down(VK_CONTROL)) mult = 0.25f;

        const auto gp = input_->gamepad();
        if (gp.connected) {
            fwd += gp.ly;
            right += gp.lx;
            up += (gp.rt - gp.lt);
            cam_yaw_ -= gp.rx * 2.2f * static_cast<float>(dt_seconds);
            cam_pitch_ = std::clamp(cam_pitch_ + gp.ry * 1.6f * static_cast<float>(dt_seconds), -1.4f, 1.4f);
        }
    }

    const float step = cam_speed_ * mult * static_cast<float>(std::clamp(dt_seconds, 0.001, 0.1));
    const float fx = -std::sin(cam_yaw_);
    const float fy = std::cos(cam_yaw_);
    const float rx = std::cos(cam_yaw_);
    const float ry = std::sin(cam_yaw_);
    cam_pos_.x += (fx * fwd + rx * right) * step;
    cam_pos_.y += (fy * fwd + ry * right) * step;
    cam_pos_.z += up * step;

    if (cam_handle_ >= 0) {
        rage::NativeCallContext sc{};
        sc.push_i32(cam_handle_);
        sc.push_vec3_packed(cam_pos_);
        sc.push_bool(true);
        inv_->invoke_guarded(nat::SET_CAM_COORD, sc);

        rage::NativeCallContext sr{};
        sr.push_i32(cam_handle_);
        sr.push_vec3_packed(rage::Vec3{cam_pitch_, 0.0f, cam_yaw_});
        sr.push_i32(2);
        sr.push_bool(true);
        inv_->invoke_guarded(nat::SET_CAM_ROT, sr);

        rage::NativeCallContext sf{};
        sf.push_i32(cam_handle_);
        sf.push_f32(cam_fov_);
        inv_->invoke_guarded(nat::SET_CAM_FOV, sf);
    }
}

void CreatorModule::shutdown() {
    if (freecam_active_) {
        freecam_active_ = false;
        freecam_dirty_ = true;
        on_script_tick(0.0);
    }
}

} // namespace nvi::modules
