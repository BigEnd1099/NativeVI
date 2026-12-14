// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"

namespace nvi::modules {

// Registers the Main Menu shell pages and the 14 root categories in clean user-defined order.
inline void register_root_menu(FeatureRegistry& reg) {
    reg.register_page({"root", "", "nav.root"});
    reg.register_page({"search", "settings", "nav.search"});
    reg.register_page({"favourites", "settings", "nav.favourites"});

    struct RootCat {
        const char* item_id;
        const char* label_key;
        const char* desc_key;
        const char* target_page;
        FeatureFlag flags = FeatureFlag::None;
    };
    constexpr RootCat kRootCats[14] = {
        {"root.player",      "menu.player",      "menu.player_desc",      "player",      FeatureFlag::None},
        {"root.teleport",    "menu.teleport",    "menu.teleport_desc",    "teleport",    FeatureFlag::None},
        {"root.weapons",     "menu.weapons",     "menu.weapons_desc",     "weapons",     FeatureFlag::None},
        {"root.veh_spawn",   "menu.veh_spawn",   "menu.veh_spawn_desc",   "veh_spawn",   FeatureFlag::None},
        {"root.veh_options", "menu.veh_options", "menu.veh_options_desc", "veh_options", FeatureFlag::None},
        {"root.wardrobe",    "menu.wardrobe",    "menu.wardrobe_desc",    "wardrobe",    FeatureFlag::None},
        {"root.animations",  "menu.animations",  "menu.animations_desc",  "animations",  FeatureFlag::None},
        {"root.peds",        "menu.peds",        "menu.peds_desc",        "peds",        FeatureFlag::None},
        {"root.inspector",   "menu.inspector",   "menu.inspector_desc",   "inspector",   FeatureFlag::NewBadge},
        {"root.world",       "menu.world",       "menu.world_desc",       "world",       FeatureFlag::None},
        {"root.visuals",     "menu.visuals",     "menu.visuals_desc",     "visuals",     FeatureFlag::NewBadge},
        {"root.mission",     "menu.mission",     "menu.mission_desc",     "mission",     FeatureFlag::NewBadge},
        {"root.creator",     "menu.creator",     "menu.creator_desc",     "creator",     FeatureFlag::None},
        {"root.settings",    "menu.settings",    "menu.settings_desc",    "settings",    FeatureFlag::None},
    };
    for (const auto& c : kRootCats) {
        reg.register_item({c.item_id, "root", c.label_key, c.desc_key,
            FeatureKind::Submenu, c.flags, 0.f, 1.f, 1.f, "",
            {}, {}, {}, {}, c.target_page});
    }
}

} // namespace nvi::modules
