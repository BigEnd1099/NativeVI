// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/teleport_module.hpp"
#include "common/i18n.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include "data/catalog_search.hpp"
#include <cmath>
#include <cstdio>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID              = 0x6471F11FF69D8A77ULL;
constexpr uint64_t DOES_ENTITY_EXIST          = 0xD1F0E9882BD42914ULL;
constexpr uint64_t GET_VEHICLE_PED_IS_USING   = 0xE5D157829F6B52FEULL;
constexpr uint64_t GET_ENTITY_COORDS          = 0x6C660BB25792A0F9ULL;
constexpr uint64_t GET_ENTITY_HEADING         = 0x91D0AAF83DCF226AULL;
constexpr uint64_t SET_ENTITY_COORDS_NO_OFF   = 0x53E25C7ADC65CCAEULL;
constexpr uint64_t IS_WAYPOINT_ACTIVE         = 0x3954A11BDFD4E440ULL;
constexpr uint64_t GET_WAYPOINT_COORDS        = 0x3C0878C4D64CF2F8ULL;
constexpr uint64_t REQUEST_COLLISION_AT_COORD = 0x9D5FCC36F5C8DF0EULL;
constexpr uint64_t LOAD_SCENE_START_SPHERE    = 0x40D0E830AEC0755AULL;
constexpr uint64_t GET_APPROX_HEIGHT_FOR_PT   = 0x12754704D63DB404ULL;
constexpr uint64_t FIND_CLOSEST_NAVMESH_PT    = 0x46B2A15AF2D22DCFULL;
} // namespace nat
} // namespace

void TeleportModule::init(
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

    load_bookmarks();

    reg_->register_page({"teleport", "root", "menu.teleport"});
    reg_->register_page({"tp_nudge", "teleport", "tp.nudge_sub"});
    reg_->register_page({"tp_bookmarks", "teleport", "tp.bookmarks_sub"});
    reg_->register_page({"tp_locations", "teleport", "tp.locations_sub"});

    reg_->register_item({"tp.waypoint", "teleport", "tp.waypoint", "tp.waypoint_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { teleport_to_waypoint(); }, {}, ""});

    reg_->register_item({"tp.nearest_road", "teleport", "tp.nearest_road", "tp.nearest_road_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { snap_to_nearest_road(); }, {}, ""});

    reg_->register_item({"tp.nudge_sub", "teleport", "tp.nudge_sub", "tp.nudge_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "tp_nudge"});
    reg_->register_item({"tp.bookmarks_sub", "teleport", "tp.bookmarks_sub", "tp.bookmarks_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "tp_bookmarks"});
    reg_->register_item({"tp.locations_sub", "teleport", "tp.locations_sub", "tp.locations_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "tp_locations"});

    // Nudge actions
    reg_->register_item({"tp.nudge_fwd", "tp_nudge", "tp.nudge_fwd", "tp.nudge_fwd_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { quick_nudge(5.0f, 0.0f); }, {}, ""});
    reg_->register_item({"tp.nudge_up", "tp_nudge", "tp.nudge_up", "tp.nudge_up_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { quick_nudge(0.0f, 3.0f); }, {}, ""});
    reg_->register_item({"tp.nudge_down", "tp_nudge", "tp.nudge_down", "tp.nudge_down_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { quick_nudge(0.0f, -2.0f); }, {}, ""});

    // Bookmarks page (save button + dynamic saved entries)
    reg_->register_item({"tp.save_bookmark", "tp_bookmarks", "tp.save_bookmark", "tp.save_bookmark_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { save_current_bookmark(); }, {}, ""});

    reg_->register_dynamic_page("tp_bookmarks", [this]() -> std::vector<FeatureItem> {
        std::vector<FeatureItem> out;
        out.reserve(bookmarks_.size());
        for (size_t i = 0; i < bookmarks_.size(); ++i) {
            const auto& bm = bookmarks_[i];
            FeatureItem it;
            it.id = "tp.bm_" + std::to_string(i);
            it.page_id = "tp_bookmarks";
            it.label_key = bm.name;
            it.desc_key = "tp.bookmark_item_desc";
            it.kind = FeatureKind::Action;
            it.action = [this, bm](uint64_t) { teleport_to_coords(bm.x, bm.y, bm.z, bm.name); };
            it.dynamic_label = [bm]() {
                char buf[48]{};
                std::snprintf(buf, sizeof(buf), "%.0f, %.0f", bm.x, bm.y);
                return std::string(buf);
            };
            out.push_back(std::move(it));
        }
        return out;
    });

    // Leonida Locations grouped dynamically by region
    if (catalogs_) {
        const auto& regions = catalogs_->location_regions();
        for (size_t r = 0; r < regions.size(); ++r) {
            const std::string pg_id = "tp_loc_reg_" + std::to_string(r);
            const std::string& rname = regions[r].name;
            reg_->register_page({pg_id, "tp_locations", rname});
            reg_->register_item({"tp.reg_" + std::to_string(r), "tp_locations", rname, "tp.region_desc",
                FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, pg_id});

            reg_->register_dynamic_page(pg_id, [this, r, pg_id]() -> std::vector<FeatureItem> {
                std::vector<FeatureItem> out;
                if (!catalogs_) return out;
                const auto& grp = catalogs_->location_regions()[r];
                const auto& locs = catalogs_->locations();
                out.reserve(grp.indices.size());
                for (size_t idx : grp.indices) {
                    const auto& loc = locs[idx];
                    FeatureItem it;
                    it.id = "tp.loc_" + loc.id;
                    it.page_id = pg_id;
                    it.label_key = loc.name;
                    it.desc_key = loc.area.empty() ? loc.district : (loc.district + " - " + loc.area);
                    it.kind = FeatureKind::Action;
                    it.action = [this, loc](uint64_t) {
                        teleport_to_coords(loc.x, loc.y, loc.z, loc.name);
                    };
                    it.dynamic_label = [loc]() { return loc.category; };
                    out.push_back(std::move(it));
                }
                return out;
            });
        }

        reg_->register_search_provider("locations", [this](std::string_view q, std::vector<FeatureItem>& out, size_t max_add) {
            if (!catalogs_) return;
            size_t added = 0;
            for (const auto& loc : catalogs_->locations()) {
                if (added >= max_add) break;
                if (data::contains_ascii_ci(loc.name, q) || data::contains_ascii_ci(loc.region, q) ||
                    data::contains_ascii_ci(loc.district, q)) {
                    FeatureItem it;
                    it.id = "tp.loc_" + loc.id;
                    it.page_id = "teleport";
                    it.label_key = loc.name;
                    it.desc_key = loc.region + " - " + loc.district;
                    it.kind = FeatureKind::Action;
                    it.action = [this, loc](uint64_t) { teleport_to_coords(loc.x, loc.y, loc.z, loc.name); };
                    it.dynamic_label = [loc]() { return loc.region; };
                    out.push_back(std::move(it));
                    ++added;
                }
            }
        });
    }
}

void TeleportModule::teleport_to_coords(float x, float y, float z, const std::string& label) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("tp_coords", [this, x, y, z, label]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;

        rage::EntityHandle target = ped;
        rage::NativeCallContext vc{};
        vc.push_handle(ped);
        vc.push_bool(false);
        if (inv_->invoke_guarded(nat::GET_VEHICLE_PED_IS_USING, vc)) {
            const auto veh = vc.result_handle();
            if (veh.valid()) {
                rage::NativeCallContext ex{};
                ex.push_handle(veh);
                if (inv_->invoke_guarded(nat::DOES_ENTITY_EXIST, ex) && ex.result_bool()) {
                    target = veh;
                }
            }
        }

        const rage::Vec3 dest{x, y, z};
        {
            rage::NativeCallContext rc{};
            rc.push_vec3_packed(dest);
            inv_->invoke_guarded(nat::REQUEST_COLLISION_AT_COORD, rc);
        }
        {
            rage::NativeCallContext ls{};
            ls.push_vec3_packed(dest);
            ls.push_f32(50.0f);
            ls.push_i32(0);
            inv_->invoke_guarded(nat::LOAD_SCENE_START_SPHERE, ls);
        }
        {
            rage::NativeCallContext sc{};
            sc.push_handle(target);
            sc.push_vec3_packed(dest);
            sc.push_bool(false);
            sc.push_bool(false);
            sc.push_bool(false);
            sc.push_f32(0.0f);
            inv_->invoke_guarded(nat::SET_ENTITY_COORDS_NO_OFF, sc);
        }
        if (ui_) {
            ui_->push_toast(i18n::tr("menu.teleport"), label, render::ToastSeverity::Success);
        }
    });
}

void TeleportModule::teleport_to_waypoint() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("tp_waypoint", [this]() {
        rage::NativeCallContext act{};
        if (!inv_->invoke_guarded(nat::IS_WAYPOINT_ACTIVE, act) || !act.result_bool()) {
            if (ui_) ui_->push_toast(i18n::tr("menu.teleport"), i18n::tr("toast.no_waypoint"), render::ToastSeverity::Warn);
            return;
        }
        rage::NativeCallContext wc{};
        if (!inv_->invoke_guarded(nat::GET_WAYPOINT_COORDS, wc)) return;
        rage::Vec3 wp = wc.result_vec3_packed();
        if (std::fabs(wp.z) < 0.05f) {
            rage::NativeCallContext gz{};
            gz.push_f32(wp.x);
            gz.push_f32(wp.y);
            if (inv_->invoke_guarded(nat::GET_APPROX_HEIGHT_FOR_PT, gz)) {
                wp.z = gz.result_f32() + 2.0f;
            } else {
                wp.z = 35.0f;
            }
        }
        teleport_to_coords(wp.x, wp.y, wp.z, i18n::tr("tp.waypoint"));
    });
}

void TeleportModule::snap_to_nearest_road() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("tp_nearest_road", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext gc{};
        gc.push_handle(ped);
        gc.push_bool(true);
        if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
        const rage::Vec3 cur = gc.result_vec3_packed();

        rage::NativeCallContext nm{};
        nm.push_vec3_packed(cur);
        nm.push_f32(150.0f);
        nm.push_i32(0);
        if (inv_->invoke_guarded(nat::FIND_CLOSEST_NAVMESH_PT, nm)) {
            const rage::Vec3 rd = nm.result_vec3_packed();
            teleport_to_coords(rd.x, rd.y, rd.z + 1.0f, i18n::tr("tp.nearest_road"));
        }
    });
}

void TeleportModule::quick_nudge(float forward_m, float up_m) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("tp_nudge", [this, forward_m, up_m]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext gc{};
        gc.push_handle(ped);
        gc.push_bool(true);
        if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
        rage::Vec3 pos = gc.result_vec3_packed();

        float heading = 0.0f;
        rage::NativeCallContext hc{};
        hc.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, hc)) heading = hc.result_f32();

        pos.x += -std::sin(heading) * forward_m;
        pos.y += std::cos(heading) * forward_m;
        pos.z += up_m;
        teleport_to_coords(pos.x, pos.y, pos.z, "Nudge");
    });
}

void TeleportModule::load_bookmarks() {
    bookmarks_.clear();
    auto doc = json::parse_file(paths::user_data_root() / L"bookmarks.json");
    if (!doc || !doc->is_array()) return;
    auto num_field = [](const json::Value& obj, const char* key, double def = 0.0) -> float {
        const auto* f = obj.find(key);
        return static_cast<float>(f ? f->as_number(def) : def);
    };
    for (const auto& item : doc->as_array()) {
        if (!item.is_object()) continue;
        TeleportBookmark bm;
        bm.name = item.get_string("name", "Bookmark");
        bm.x = num_field(item, "x");
        bm.y = num_field(item, "y");
        bm.z = num_field(item, "z");
        bookmarks_.push_back(std::move(bm));
    }
}

void TeleportModule::save_bookmarks() const {
    json::Array arr;
    for (const auto& bm : bookmarks_) {
        json::Object obj;
        obj["name"] = json::Value(bm.name);
        obj["x"] = json::Value(static_cast<double>(bm.x));
        obj["y"] = json::Value(static_cast<double>(bm.y));
        obj["z"] = json::Value(static_cast<double>(bm.z));
        arr.emplace_back(std::move(obj));
    }
    json::write_file(paths::user_data_root() / L"bookmarks.json", json::Value(std::move(arr)));
}

void TeleportModule::save_current_bookmark() {
    if (!fibers_) return;
    fibers_->spawn_job("tp_save_bm", [this]() {
        rage::NativeCallContext pc{};
        if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return;
        const auto ped = pc.result_handle();
        if (!ped.valid()) return;
        rage::NativeCallContext gc{};
        gc.push_handle(ped);
        gc.push_bool(true);
        if (!inv_->invoke_guarded(nat::GET_ENTITY_COORDS, gc)) return;
        const auto pos = gc.result_vec3_packed();
        char name_buf[48]{};
        std::snprintf(name_buf, sizeof(name_buf), "Spot #%zu (%.0f, %.0f)",
                      bookmarks_.size() + 1, pos.x, pos.y);
        bookmarks_.push_back(TeleportBookmark{name_buf, pos.x, pos.y, pos.z});
        save_bookmarks();
        if (ui_) ui_->push_toast(i18n::tr("tp.bookmarks_sub"), name_buf, render::ToastSeverity::Success);
    });
}

} // namespace nvi::modules
