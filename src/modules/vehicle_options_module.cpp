// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/vehicle_options_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include "common/logger.hpp"
#include "core/seh_boundary.hpp"
#include <Xinput.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t DOES_ENTITY_EXIST        = 0xD1F0E9882BD42914ULL;
constexpr uint64_t GET_ENTITY_MODEL         = 0x6DEF2C9A2589560CULL;
constexpr uint64_t GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FEULL;
constexpr uint64_t SET_ENTITY_INVINCIBLE    = 0x3BD903475A3C78C9ULL;
constexpr uint64_t GET_ENTITY_ROTATION      = 0x3CD34B701F635079ULL;
constexpr uint64_t SET_VEHICLE_FIXED        = 0x562E51A9867EED7DULL;
constexpr uint64_t SET_VEH_ENGINE_HEALTH    = 0x74B9AB107423A466ULL; // [0..1]
constexpr uint64_t SET_VEH_BODY_HEALTH      = 0x0D73985FAA33551BULL; // [0..1]
constexpr uint64_t SET_VEH_PETROL_HEALTH    = 0x1C4136B3954D6E71ULL; // [0..1]
constexpr uint64_t SET_VEHICLE_DIRT_LEVEL   = 0x116EA2F58A73CB9FULL;
constexpr uint64_t SET_VEH_ON_GROUND        = 0xFE1F80AD8D9CCCDAULL;
constexpr uint64_t SET_TYRES_CAN_BURST      = 0xCAEF901A142F5B16ULL;
constexpr uint64_t SET_PETROL_FRACTION      = 0x27AF2B2CB362AC7BULL;
constexpr uint64_t SET_MIN_PETROL_FRACTION  = 0x6B5AE56CDDA2D72AULL;
constexpr uint64_t OVERRIDE_NITROUS_CAP     = 0x20040CD6E8318D64ULL;
constexpr uint64_t SET_NITROUS_LEVEL        = 0xF8608BD96BB7A1E7ULL;
constexpr uint64_t SET_VEHICLE_DOORS_LOCKED = 0xF8A2AA2669087595ULL;
constexpr uint64_t SET_VEHICLE_LOCKED_PED   = 0x88EA2F09E464074EULL;
constexpr uint64_t SET_VEHICLE_NEEDS_HOTWIRE= 0xE645C63385285F13ULL;
constexpr uint64_t SET_VEHICLE_NEEDS_KEYS   = 0xE0EF4FFB6A7C23C7ULL;
constexpr uint64_t SET_VEHICLE_NEVER_UNLOCKS= 0xEF7185CF3B34C7C6ULL;
constexpr uint64_t SET_VEHICLE_ALARM        = 0xAF1B44ADE11A2AB3ULL;
constexpr uint64_t SET_VEHICLE_OWNED_PLAYER = 0x12C6863A44A5C057ULL;
constexpr uint64_t SET_VEHICLE_CONSIDERED   = 0x93A7DA1AAB7FF2C7ULL;
constexpr uint64_t SET_VEHICLE_IS_STOLEN    = 0x200DA36593CD037EULL;
constexpr uint64_t IS_VEHICLE_STOLEN        = 0x14E9193CDDCCA2CFULL;
constexpr uint64_t SET_VEHICLE_WANTED_INF   = 0x02AFE25D3E7BD0BFULL;
constexpr uint64_t SET_VEHICLE_NO_STEAL_AMB = 0xA654094DF6368F51ULL;
constexpr uint64_t SET_VEHICLE_LOCKED_ALL   = 0x56B70723DC7E6882ULL;
constexpr uint64_t CLEAR_VEH_ACCESS_FLAGS   = 0xBF4D48DAFE1A0EC1ULL;
constexpr uint64_t SET_VEHICLE_FWD_SPEED    = 0x60ED09180606D50BULL;
constexpr uint64_t SET_VEHICLE_LIGHTS       = 0x6AD351829D60F5F1ULL;
constexpr uint64_t SET_VEHICLE_SIREN        = 0xBF8DB1700AE93DC1ULL;
constexpr uint64_t SET_VEHICLE_ENGINE_ON    = 0x3465D18749B305EBULL;
constexpr uint64_t DELETE_VEHICLE           = 0x73B58F071DF56F62ULL;
constexpr uint64_t GET_ENTITY_SPEED         = 0x5ACC207E04945AEFULL;
constexpr uint64_t SET_VEH_CHEAT_POWER      = 0xAD41E5E73182066BULL;
constexpr uint64_t MODIFY_VEH_TOP_SPEED     = 0x8B353295CA526C73ULL;
constexpr uint64_t SET_VEH_DEFORM_DISABLED  = 0xDD0FC4180A6C4582ULL;
constexpr uint64_t SET_VEHICLE_GRAVITY      = 0x588ADBCC60B33179ULL;
constexpr uint64_t SET_VEHICLE_STRONG       = 0x36077FC254CEAAEAULL;
constexpr uint64_t SET_VEH_STRONG_AXLES     = 0x5BA55E03DADDAC37ULL;
constexpr uint64_t SET_VEH_UNBREAK_LIGHTS   = 0xFD75FA0D36FC7AA1ULL;
constexpr uint64_t SET_VEHICLE_DOOR_OPEN    = 0x5B98DBEDAAF31C6DULL;
constexpr uint64_t SET_VEHICLE_DOOR_SHUT    = 0xE02F15F695C3DB46ULL;
constexpr uint64_t SET_VEHICLE_DOORS_SHUT   = 0xA4EE0DA55B00329BULL;
constexpr uint64_t SET_VEH_INTERIOR_LIGHT   = 0x0A0EB658A09199B2ULL;
constexpr uint64_t SET_VEH_INDICATOR_LIGHTS = 0x1561A233A564614AULL;
constexpr uint64_t SET_VEH_MUTED_SIRENS     = 0xA8F21F3C1960BF50ULL;

// Granular RAGE9 Vehicle Customs & Mod-Item System (1.0.2.1 verified hashes)
constexpr uint64_t SET_VEHICLE_MOD_KIT           = 0x3A33F4F946FA55EEULL; // h,i32->
constexpr uint64_t GET_MOD_SLOTS_FOR_VEHICLE     = 0x2E5604C482904422ULL; // h,u64->
constexpr uint64_t GET_MOD_ITEMS_FOR_SLOT        = 0x0E0FD900737C79F8ULL; // h,u32,u64,u64->
constexpr uint64_t GET_MOD_ITEMS_IN_SLOT_ON_VEH  = 0xE51D7285C47A12D1ULL; // h,u32,u64->
constexpr uint64_t GET_VEHICLE_MODEL_SLOT_ITEMS  = 0xC08ADF8833F50C7FULL; // u32,u32,u64->b
constexpr uint64_t GET_MOD_ITEMS_ON_VEHICLE      = 0xA94B764BC661FD57ULL; // h,u64->
constexpr uint64_t GET_MOD_KIT_ITEMS             = 0x16622DEA083F0D14ULL; // h,u64->b
constexpr uint64_t GET_CURRENT_MOD_ITEM_IN_SLOT  = 0x5F92584040AFFA8BULL; // h,u32->i32
constexpr uint64_t GET_VEHICLE_MOD_ITEM_SLOT     = 0xAC7E989CA0303B7AULL; // u32->u32
constexpr uint64_t GET_VEHICLE_MOD_CATEGORY      = 0x40A1B1F0CA052032ULL; // u32->i32
constexpr uint64_t IS_MOD_INSTALLED_ON_VEHICLE   = 0x2A3EF9B7C56C783AULL; // h,u32->b
constexpr uint64_t PRELOAD_MOD_ITEM_ASSET        = 0x813BB26FB97959B2ULL; // u32->
constexpr uint64_t ADD_MOD_ITEM_TO_VEHICLE       = 0xF8D9720AB9633C40ULL; // h,u32->
constexpr uint64_t REMOVE_MOD_ITEM_FROM_VEHICLE  = 0xBAF45734DD937C4EULL; // h,u32->
constexpr uint64_t GET_PURCHASABLE_PAINT_RGB     = 0xCC9674C536710C5CULL; // u32,i32*,i32*,i32*->b
constexpr uint64_t GET_POSSIBLE_PRESETS_FOR_VEH  = 0xC16C62D9131B10A7ULL; // h,u64->
constexpr uint64_t APPLY_VEHICLE_PRESET_BY_HASH  = 0x6641A3E95C5A9BCFULL; // h,u32->
constexpr uint64_t SET_TYRE_PRESET               = 0x26C8AB6462ED073BULL; // h,i32->
constexpr uint64_t SET_VEHICLE_TYRE_BULLETPROOF  = 0x066BB7701A1F08A3ULL; // h,i32,b->
constexpr uint64_t SET_VEHICLE_WHEELS_CAN_BREAK  = 0xFD8A04887C6EC83BULL; // h,b->
constexpr uint64_t SUPPRESS_NEONS_ON_VEHICLE     = 0x2D3301DFFC5A2B99ULL; // h,b->
constexpr uint64_t RESET_VEHICLE_PLATE_TEXT      = 0x627BE048D91DF1C7ULL; // h->
constexpr uint64_t IS_VEHICLE_EXTRA_TURNED_ON    = 0xDAE82BAE3137EEBDULL; // h,i32->b
constexpr uint64_t LOWER_CONVERTIBLE_ROOF        = 0x2B04D92D74EB602DULL; // h,b->
constexpr uint64_t RAISE_CONVERTIBLE_ROOF        = 0x7B979FB614C5499EULL; // h,b->
constexpr uint64_t GET_CONVERTIBLE_ROOF_STATE    = 0xB0FD0B996326BA85ULL; // h->u32
constexpr uint64_t REQUEST_VEH_HIGH_DETAIL       = 0x742DDCA87B47E108ULL; // h->
} // namespace nat

constexpr std::array<const char*, 3> kLightLabels{{"Auto", "Off", "Force On"}};
constexpr std::array<const char*, 2> kSpeedUnitLabels{{"KM/H", "MPH"}};

constexpr std::array<const char*, 5> kEngineLabels{{"Stock", "Stage 1", "Stage 2", "Stage 3", "Stage 4"}};
constexpr std::array<const char*, 4> kTier4Labels{{"Stock", "Street", "Sport", "Race"}};
constexpr std::array<const char*, 5> kSuspLabels{{"Stock", "Lowered", "Street", "Sport", "Competition"}};
constexpr std::array<const char*, 6> kArmorLabels{{"0%", "20%", "40%", "60%", "80%", "100%"}};

struct PaintPreset {
    const char* name;
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

constexpr std::array<PaintPreset, 16> kPaintPresets{{
    {"Obsidian Black",   12,  13,  16},
    {"Alpine White",    242, 244, 247},
    {"Graphite Metallic", 58,  63,  71},
    {"Miami Vice Pink", 242,  68, 152},
    {"Leonida Coral",   255, 102,  82},
    {"Electric Blue",    28, 108, 245},
    {"Racing Red",      205,  24,  34},
    {"Emerald Green",    22, 148,  84},
    {"Sunset Gold",     228, 168,  42},
    {"Midnight Purple",  74,  28, 130},
    {"Nardo Grey",      118, 124, 132},
    {"Matte Sand",      192, 174, 142},
    {"Brushed Aluminum",176, 184, 194},
    {"Pure Chrome",     224, 230, 236},
    {"Carbon Black",     22,  24,  28},
    {"Sunset Orange",   245, 106,  24},
}};

constexpr std::array<const char*, 5> kFinishLabels{{"Gloss", "Metallic", "Matte", "Pearlescent", "Chrome"}};
constexpr std::array<const char*, 5> kTintLabels{{"None", "Light Smoke", "Dark Smoke", "Limo", "Green"}};
constexpr std::array<const char*, 8> kNeonLabels{{"White", "Miami Pink", "Electric Blue", "Leonida Coral", "Emerald", "Gold", "Violet", "Red"}};
constexpr std::array<const char*, 6> kXenonLabels{{"Stock", "Xenon", "Blue", "Pink", "Gold", "Red"}};
constexpr std::array<const char*, 6> kHornLabels{{"Stock", "Truck", "Cop", "Clown", "Musical", "Airhorn"}};

struct BodySlotMeta {
    const char* id;
    const char* key;
    const char* slot_name;
};

constexpr std::array<BodySlotMeta, 11> kBodySlots{{
    {"vopt.customs.spoiler",      "vopt.customs.spoiler",      "MOD_SPOILER"},
    {"vopt.customs.front_bumper", "vopt.customs.front_bumper", "MOD_BUMPER_F"},
    {"vopt.customs.rear_bumper",  "vopt.customs.rear_bumper",  "MOD_BUMPER_R"},
    {"vopt.customs.skirts",       "vopt.customs.skirts",       "MOD_SKIRTS"},
    {"vopt.customs.exhaust",      "vopt.customs.exhaust",      "MOD_EXHAUST"},
    {"vopt.customs.grille",       "vopt.customs.grille",       "MOD_GRILLE"},
    {"vopt.customs.hood",         "vopt.customs.hood",         "MOD_HOOD"},
    {"vopt.customs.fenders",      "vopt.customs.fenders",      "MOD_FENDERS"},
    {"vopt.customs.roof",         "vopt.customs.roof",         "MOD_ROOF"},
    {"vopt.customs.rollcage",     "vopt.customs.rollcage",     "MOD_CHASSIS"},
    {"vopt.customs.livery",       "vopt.customs.livery",       "MOD_LIVERY"},
}};

int wrap_idx(float v, int n) noexcept {
    if (n <= 0) return 0;
    const int r = static_cast<int>(std::lround(v)) % n;
    return r < 0 ? r + n : r;
}

std::string part_label(int idx) {
    if (idx <= 0) return "Stock";
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "Part #%d", idx);
    return buf;
}

// Safely extracts 32-bit hashes from any RAGE9 script array layout:
//  - [cap, elem0, elem1, ...] (null-terminated)
//  - [count, elem0, elem1, ...] (when native overwrites buf[0] with count)
//  - [cap, count, elem0, elem1, ...] (2-cell header)
//  - Indirect RAGE9 1.0.2.1 scrArray pointer written into buf[0]:
//      +0x00: vtable/type ptr (>= 0x100000000), +0x08: count(lo32)/cap(hi32),
//      +0x10: element stride (4 or 8), +0x20: tail header/sentinel, +0x28: packed elements[count]
constexpr uint32_t kNullModSentinel = 0xC2AA4288U;

std::vector<uint32_t> parse_rage_u32_array(const uint64_t* buf, size_t buf_qwords, size_t init_cap, const char* tag = nullptr) {
    std::vector<uint32_t> out;
    if (!buf || buf_qwords < 2) return out;
    const uint64_t w0 = buf[0];
    const uint64_t w1 = buf[1];
    const uint64_t w2 = (buf_qwords >= 3) ? buf[2] : 0ULL;

    if (w0 >= 0x10000000ULL && w0 <= 0x7FFFFFFFFFFFULL && w1 == 0) {
        std::array<uint64_t, 8> hdr{};
        if (nvi::core::seh_try_read_memory(reinterpret_cast<const void*>(w0), hdr.data(), sizeof(hdr))) {
            if (tag) {
                NVI_LOG_INFO("VehicleScan %s ptr 0x%llX -> [0x%llX, 0x%llX, 0x%llX, 0x%llX]",
                             tag, w0, hdr[0], hdr[1], hdr[2], hdr[3]);
            }
            if (hdr[0] >= 0x100000000ULL) {
                constexpr size_t kHdrBytes = 40U; // 0x28 proven RAGE9 scrArray header
                const uint32_t cnt = static_cast<uint32_t>(hdr[1] & 0xFFFFFFFFULL);
                const size_t stride = (hdr[2] == 8ULL) ? 8U : 4U;
                if (cnt > 0 && cnt <= 2048U) {
                    const size_t total_bytes = kHdrBytes + static_cast<size_t>(cnt) * stride;
                    std::vector<uint8_t> raw(total_bytes, 0);
                    if (nvi::core::seh_try_read_memory(reinterpret_cast<const void*>(w0), raw.data(), raw.size())) {
                        out.reserve(cnt);
                        for (uint32_t i = 0; i < cnt; ++i) {
                            uint32_t v = 0;
                            std::memcpy(&v, raw.data() + kHdrBytes + static_cast<size_t>(i) * stride, sizeof(v));
                            if (v != 0 && v != kNullModSentinel) out.push_back(v);
                        }
                        if (tag && !out.empty()) {
                            NVI_LOG_INFO("VehicleScan %s parsed %zu/%u elems (first=0x%08X)",
                                         tag, out.size(), cnt, out[0]);
                        }
                    }
                }
                return out;
            }
            if (hdr[0] > 0 && hdr[0] <= 256 && hdr[1] != 0) {
                const size_t cnt = static_cast<size_t>(hdr[0]);
                std::vector<uint64_t> tmp(cnt + 1, 0ULL);
                if (nvi::core::seh_try_read_memory(reinterpret_cast<const void*>(w0), tmp.data(), tmp.size() * sizeof(uint64_t))) {
                    for (size_t i = 0; i < cnt; ++i) {
                        const uint32_t v = static_cast<uint32_t>(tmp[1 + i] & 0xFFFFFFFFULL);
                        if (v == 0) break;
                        if (v != kNullModSentinel) out.push_back(v);
                    }
                }
            }
        }
        return out;
    }

    size_t start = 1;
    size_t limit = buf_qwords - 1;
    if (w0 != init_cap) {
        if (w0 == 0) return out;
        start = 1;
        limit = static_cast<size_t>(std::min<uint64_t>(w0, buf_qwords - 1));
    } else if (w1 == 0) {
        return out;
    } else if (w1 <= init_cap && buf_qwords >= 3 && w2 > init_cap) {
        start = 2;
        limit = static_cast<size_t>(std::min<uint64_t>(w1, buf_qwords - 2));
    }

    out.reserve(limit);
    for (size_t i = 0; i < limit && (start + i) < buf_qwords; ++i) {
        const uint32_t v = static_cast<uint32_t>(buf[start + i] & 0xFFFFFFFFULL);
        if (v == 0) break;
        out.push_back(v);
    }
    return out;
}

bool match_slot_name(uint32_t candidate_hash, const char* base_name) {
    if (!base_name || !*base_name || candidate_hash == 0) return false;
    if (candidate_hash == hash::joaat32(base_name)) return true;

    // Strip optional "MOD_" prefix and test common RAGE9 slot naming conventions
    const char* raw = (std::strncmp(base_name, "MOD_", 4) == 0) ? (base_name + 4) : base_name;
    const std::array<std::string, 8> candidates{{
        std::string(raw),
        "VMT_" + std::string(raw),
        "SLOT_" + std::string(raw),
        "CARMOD_" + std::string(raw),
        "VEH_MOD_" + std::string(raw),
        "MOD_KIT_" + std::string(raw),
        "VEH_" + std::string(raw),
        "CUSTOM_" + std::string(raw),
    }};
    for (const auto& c : candidates) {
        if (candidate_hash == hash::joaat32(c)) return true;
    }

    auto any_of = [candidate_hash](std::initializer_list<const char*> names) {
        for (const char* n : names) {
            if (candidate_hash == hash::joaat32(n)) return true;
        }
        return false;
    };

    if (std::strcmp(raw, "SPOILER") == 0) return any_of({"spoilers", "wing", "rear_wing", "mod_wing"});
    if (std::strcmp(raw, "BUMPER_F") == 0) return any_of({"mod_front_bumper", "front_bumper", "bumper_front", "frontbumper", "bumper_fr"});
    if (std::strcmp(raw, "BUMPER_R") == 0) return any_of({"mod_rear_bumper", "rear_bumper", "bumper_rear", "rearbumper", "bumper_rr"});
    if (std::strcmp(raw, "SKIRTS") == 0) return any_of({"skirt", "side_skirt", "side_skirts", "sideskirt", "sideskirts", "mod_skirt"});
    if (std::strcmp(raw, "EXHAUST") == 0) return any_of({"exhausts", "muffler", "mufflers", "exhaust_tip"});
    if (std::strcmp(raw, "GRILLE") == 0) return any_of({"grilles", "grill", "front_grille"});
    if (std::strcmp(raw, "HOOD") == 0) return any_of({"bonnet", "hoods", "bonnets", "mod_bonnet"});
    if (std::strcmp(raw, "FENDER") == 0) return any_of({"fenders", "front_fender", "rear_fender", "arch", "arches", "arch_cover"});
    if (std::strcmp(raw, "ROOF") == 0) return any_of({"roofs", "roof_mod"});
    if (std::strcmp(raw, "ROLLCAGE") == 0) return any_of({"roll_cage", "cage", "chassis", "interior_cage"});
    if (std::strcmp(raw, "LIVERY") == 0) return any_of({"liveries", "decal", "decals", "wrap", "livery_1"});
    if (std::strcmp(raw, "ENGINE") == 0) return any_of({"engine_tune", "engine_upgrade", "ems_upgrade", "engine_mod"});
    if (std::strcmp(raw, "BRAKES") == 0) return any_of({"brake", "brake_upgrade", "brakes_upgrade"});
    if (std::strcmp(raw, "TRANSMISSION") == 0) return any_of({"gearbox", "transmission_upgrade"});
    if (std::strcmp(raw, "SUSPENSION") == 0) return any_of({"suspension_upgrade", "ride_height"});
    if (std::strcmp(raw, "ARMOR") == 0) return any_of({"armour", "armor_upgrade", "armour_upgrade"});
    if (std::strcmp(raw, "TURBO") == 0) return any_of({"turbo_upgrade", "forced_induction", "supercharger"});
    if (std::strcmp(raw, "NITROUS") == 0) return any_of({"nitro", "nos", "nitro_kit"});
    if (std::strcmp(raw, "WINDOW_TINT") == 0) return any_of({"window_tint", "tint", "windows", "glass_tint"});
    if (std::strcmp(raw, "NEON") == 0) return any_of({"neons", "underglow", "neon_kit"});
    if (std::strcmp(raw, "XENON") == 0) return any_of({"headlights", "xenons", "lights", "headlight_colour"});
    if (std::strcmp(raw, "HORNS") == 0) return any_of({"horn", "horns"});
    return false;
}

} // namespace

void VehicleOptionsModule::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    core::OnlineGuard* online,
    input::InputManager* input,
    render::LinearUI* ui) {
    reg_ = reg;
    inv_ = inv;
    fibers_ = fibers;
    online_ = online;
    input_ = input;
    ui_ = ui;

    reg_->register_page({"veh_options", "root", "menu.veh_options"});
    reg_->register_page({"vopt_customs", "veh_options", "vopt.customs_sub"});
    reg_->register_page({"vopt_customs_perf", "vopt_customs", "vopt.customs.perf_sub"});
    reg_->register_page({"vopt_customs_body", "vopt_customs", "vopt.customs.body_sub"});
    reg_->register_page({"vopt_customs_paint", "vopt_customs", "vopt.customs.paint_sub"});
    reg_->register_page({"vopt_customs_wheels", "vopt_customs", "vopt.customs.wheels_sub"});
    reg_->register_page({"vopt_customs_slots", "vopt_customs", "vopt.customs.slots_sub"});
    reg_->register_page({"vopt_perf", "veh_options", "vopt.perf_sub"});
    reg_->register_page({"vopt_doors", "veh_options", "vopt.doors_sub"});

    reg_->register_item({"vopt.customs_sub", "veh_options", "vopt.customs_sub", "vopt.customs_sub_desc",
        FeatureKind::Submenu, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_customs"});
    reg_->register_item({"vopt.perf_sub", "veh_options", "vopt.perf_sub", "vopt.perf_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_perf"});
    reg_->register_item({"vopt.doors_sub", "veh_options", "vopt.doors_sub", "vopt.doors_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_doors"});

    // Vehicle Customs hub + 5 granular submenus
    reg_->register_item({"vopt.customs.perf_sub", "vopt_customs", "vopt.customs.perf_sub", "vopt.customs.perf_sub_desc",
        FeatureKind::Submenu, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_customs_perf"});
    reg_->register_item({"vopt.customs.body_sub", "vopt_customs", "vopt.customs.body_sub", "vopt.customs.body_sub_desc",
        FeatureKind::Submenu, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_customs_body"});
    reg_->register_item({"vopt.customs.paint_sub", "vopt_customs", "vopt.customs.paint_sub", "vopt.customs.paint_sub_desc",
        FeatureKind::Submenu, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_customs_paint"});
    reg_->register_item({"vopt.customs.wheels_sub", "vopt_customs", "vopt.customs.wheels_sub", "vopt.customs.wheels_sub_desc",
        FeatureKind::Submenu, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_customs_wheels"});
    reg_->register_item({"vopt.customs.slots_sub", "vopt_customs", "vopt.customs.slots_sub", "vopt.customs.slots_sub_desc",
        FeatureKind::Submenu, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "vopt_customs_slots"});

    reg_->register_item({"vopt.customs.scan", "vopt_customs", "vopt.customs.scan", "vopt.customs.scan_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { scan_current_vehicle_slots(); },
        [this]() { return std::to_string(discovered_slots_.size()) + " slots"; }, ""});

    reg_->register_item({"vopt.customs.max_perf", "vopt_customs", "vopt.customs.max_perf", "vopt.customs.max_perf_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { max_out_performance(); }, {}, ""});

    reg_->register_item({"vopt.customs.reset_stock", "vopt_customs", "vopt.customs.reset_stock", "vopt.customs.reset_stock_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { reset_all_mods_to_stock(); }, {}, ""});

    reg_->register_item({"vopt.customs.convertible_roof", "vopt_customs", "vopt.customs.convertible_roof", "vopt.customs.convertible_roof_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { toggle_convertible_roof(); },
        [this]() { return std::string(roof_lowered_ ? "Lowered" : "Raised"); }, ""});

    reg_->register_item({"vopt.customs.high_detail", "vopt_customs", "vopt.customs.high_detail", "vopt.customs.high_detail_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { request_high_detail_model(); }, {}, ""});

    reg_->register_item({"vopt.customs.next_preset", "vopt_customs", "vopt.customs.next_preset", "vopt.customs.next_preset_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { cycle_vehicle_preset(1); },
        [this]() {
            if (preset_hashes_.empty()) return std::string("None");
            char b[24]{};
            std::snprintf(b, sizeof(b), "%d / %zu", preset_idx_ + 1, preset_hashes_.size());
            return std::string(b);
        }, ""});

    reg_->register_item({"vopt.customs.prev_preset", "vopt_customs", "vopt.customs.prev_preset", "vopt.customs.prev_preset_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { cycle_vehicle_preset(-1); }, {}, ""});

    // 1) Performance Mods
    reg_->register_item({"vopt.customs.engine", "vopt_customs_perf", "vopt.customs.engine", "vopt.customs.engine_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 4.f, 1.f, "",
        [this]() { return static_cast<float>(engine_stage_); },
        [this](float v) {
            engine_stage_ = wrap_idx(v, static_cast<int>(kEngineLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_ENGINE"), "MOD_ENGINE", engine_stage_);
        },
        {}, [this]() { return std::string(kEngineLabels[static_cast<size_t>(engine_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.brakes", "vopt_customs_perf", "vopt.customs.brakes", "vopt.customs.brakes_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 3.f, 1.f, "",
        [this]() { return static_cast<float>(brakes_stage_); },
        [this](float v) {
            brakes_stage_ = wrap_idx(v, static_cast<int>(kTier4Labels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_BRAKES"), "MOD_BRAKES", brakes_stage_);
        },
        {}, [this]() { return std::string(kTier4Labels[static_cast<size_t>(brakes_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.transmission", "vopt_customs_perf", "vopt.customs.transmission", "vopt.customs.transmission_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 3.f, 1.f, "",
        [this]() { return static_cast<float>(transmission_stage_); },
        [this](float v) {
            transmission_stage_ = wrap_idx(v, static_cast<int>(kTier4Labels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_TRANSMISSION"), "MOD_TRANSMISSION", transmission_stage_);
        },
        {}, [this]() { return std::string(kTier4Labels[static_cast<size_t>(transmission_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.suspension", "vopt_customs_perf", "vopt.customs.suspension", "vopt.customs.suspension_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 4.f, 1.f, "",
        [this]() { return static_cast<float>(suspension_stage_); },
        [this](float v) {
            suspension_stage_ = wrap_idx(v, static_cast<int>(kSuspLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_SUSPENSION"), "MOD_SUSPENSION", suspension_stage_);
        },
        {}, [this]() { return std::string(kSuspLabels[static_cast<size_t>(suspension_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.armor", "vopt_customs_perf", "vopt.customs.armor", "vopt.customs.armor_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 5.f, 1.f, "",
        [this]() { return static_cast<float>(armor_stage_); },
        [this](float v) {
            armor_stage_ = wrap_idx(v, static_cast<int>(kArmorLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_ARMOR"), "MOD_ARMOR", armor_stage_);
        },
        {}, [this]() { return std::string(kArmorLabels[static_cast<size_t>(armor_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.turbo", "vopt_customs_perf", "vopt.customs.turbo", "vopt.customs.turbo_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return turbo_enabled_ ? 1.f : 0.f; },
        [this](float v) {
            turbo_enabled_ = v > 0.5f;
            apply_mod_slot_or_perf(hash::joaat32("MOD_TURBO"), "MOD_TURBO", turbo_enabled_ ? 1 : 0);
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.nitro_install", "vopt_customs_perf", "vopt.customs.nitro_install", "vopt.customs.nitro_install_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return nitro_installed_ ? 1.f : 0.f; },
        [this](float v) {
            nitro_installed_ = v > 0.5f;
            apply_mod_slot_or_perf(hash::joaat32("MOD_NITROUS"), "MOD_NITROUS", nitro_installed_ ? 1 : 0);
            if (nitro_installed_) refill_nitrous();
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.nitro_unlimited", "vopt_customs_perf", "vopt.customs.nitro_unlimited", "vopt.customs.nitro_unlimited_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return nitro_unlimited_ ? 1.f : 0.f; },
        [this](float v) {
            nitro_unlimited_ = v > 0.5f;
            if (nitro_unlimited_ && !nitro_installed_) {
                nitro_installed_ = true;
                apply_mod_slot_or_perf(hash::joaat32("MOD_NITROUS"), "MOD_NITROUS", 1);
            }
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.nitro_refill", "vopt_customs_perf", "vopt.customs.nitro_refill", "vopt.customs.nitro_refill_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { refill_nitrous(); }, {}, ""});

    reg_->register_item({"vopt.customs.nitro_capacity", "vopt_customs_perf", "vopt.customs.nitro_capacity", "vopt.customs.nitro_capacity_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 1.0f, 5.0f, 0.5f, "%.1fx",
        [this]() { return nitro_capacity_; },
        [this](float v) {
            nitro_capacity_ = std::clamp(v, 1.0f, 5.0f);
            refill_nitrous();
        }, {}, {}, ""});

    // 2) Aero & Bodywork (11 individual part selectors, adaptive range after scan)
    for (size_t i = 0; i < kBodySlots.size(); ++i) {
        const auto& bs = kBodySlots[i];
        const uint32_t slot_h = hash::joaat32(bs.slot_name);
        reg_->register_item({bs.id, "vopt_customs_body", bs.key, "vopt.customs.body_part_desc",
            FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 4096.f, 1.f, "",
            [this, i]() { return static_cast<float>(body_parts_[i]); },
            [this, i, slot_h, alias = bs.slot_name](float v) {
                const auto* ds = find_discovered_slot(slot_h, alias);
                const int n_choices = (ds && !ds->item_hashes.empty())
                                    ? static_cast<int>(ds->item_hashes.size()) + 1
                                    : 13;
                body_parts_[i] = wrap_idx(v, n_choices);
                apply_mod_slot_or_perf(slot_h, alias, body_parts_[i]);
            },
            {},
            [this, i, slot_h, alias = bs.slot_name]() -> std::string {
                const auto* ds = find_discovered_slot(slot_h, alias);
                if (last_scanned_veh_.valid() && !ds) {
                    return "N/A";
                }
                if (body_parts_[i] <= 0) {
                    return (ds && ds->orig_item_hash != 0) ? "Original" : "Stock";
                }
                if (ds && !ds->item_hashes.empty()) {
                    char buf[32]{};
                    std::snprintf(buf, sizeof(buf), "Part %d / %zu", body_parts_[i], ds->item_hashes.size());
                    return buf;
                }
                return part_label(body_parts_[i]);
            },
            ""});
    }

    // 3) Paint & Finish
    reg_->register_item({"vopt.customs.primary_color", "vopt_customs_paint", "vopt.customs.primary_color", "vopt.customs.primary_color_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 15.f, 1.f, "",
        [this]() { return static_cast<float>(primary_color_idx_); },
        [this](float v) {
            primary_color_idx_ = wrap_idx(v, static_cast<int>(kPaintPresets.size()));
            if (live_paint_preview_) apply_paint();
        },
        {}, [this]() { return std::string(kPaintPresets[static_cast<size_t>(primary_color_idx_)].name); }, ""});

    reg_->register_item({"vopt.customs.primary_finish", "vopt_customs_paint", "vopt.customs.primary_finish", "vopt.customs.primary_finish_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 4.f, 1.f, "",
        [this]() { return static_cast<float>(primary_finish_idx_); },
        [this](float v) {
            primary_finish_idx_ = wrap_idx(v, static_cast<int>(kFinishLabels.size()));
            if (live_paint_preview_) apply_paint();
        },
        {}, [this]() { return std::string(kFinishLabels[static_cast<size_t>(primary_finish_idx_)]); }, ""});

    reg_->register_item({"vopt.customs.secondary_color", "vopt_customs_paint", "vopt.customs.secondary_color", "vopt.customs.secondary_color_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 15.f, 1.f, "",
        [this]() { return static_cast<float>(secondary_color_idx_); },
        [this](float v) {
            secondary_color_idx_ = wrap_idx(v, static_cast<int>(kPaintPresets.size()));
            if (live_paint_preview_) apply_paint();
        },
        {}, [this]() { return std::string(kPaintPresets[static_cast<size_t>(secondary_color_idx_)].name); }, ""});

    reg_->register_item({"vopt.customs.match_secondary", "vopt_customs_paint", "vopt.customs.match_secondary", "vopt.customs.match_secondary_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            secondary_color_idx_ = primary_color_idx_;
            apply_paint();
        }, {}, ""});

    reg_->register_item({"vopt.customs.pearlescent", "vopt_customs_paint", "vopt.customs.pearlescent", "vopt.customs.pearlescent_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 15.f, 1.f, "",
        [this]() { return static_cast<float>(pearlescent_idx_); },
        [this](float v) {
            pearlescent_idx_ = wrap_idx(v, static_cast<int>(kPaintPresets.size()));
            if (live_paint_preview_) apply_paint();
        },
        {}, [this]() { return std::string(kPaintPresets[static_cast<size_t>(pearlescent_idx_)].name); }, ""});

    reg_->register_item({"vopt.customs.live_paint", "vopt_customs_paint", "vopt.customs.live_paint", "vopt.customs.live_paint_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return live_paint_preview_ ? 1.f : 0.f; },
        [this](float v) { live_paint_preview_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.customs.apply_paint", "vopt_customs_paint", "vopt.customs.apply_paint", "vopt.customs.apply_paint_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { apply_paint(); }, {}, ""});

    reg_->register_item({"vopt.customs.restore_paint", "vopt_customs_paint", "vopt.customs.restore_paint", "vopt.customs.restore_paint_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { restore_original_paint(); }, {}, ""});

    // 4) Wheels, Glass & Lights
    reg_->register_item({"vopt.customs.tyre_preset", "vopt_customs_wheels", "vopt.customs.tyre_preset", "vopt.customs.tyre_preset_desc",
        FeatureKind::IntSlider, FeatureFlag::None, 0.f, 12.f, 1.f, "#%d",
        [this]() { return static_cast<float>(tyre_preset_); },
        [this](float v) {
            tyre_preset_ = std::clamp(static_cast<int>(std::lround(v)), 0, 12);
            if (!fibers_) return;
            fibers_->spawn_job("veh_tyre_preset", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext c{};
                c.push_handle(veh);
                c.push_i32(tyre_preset_);
                inv_->invoke_guarded(nat::SET_TYRE_PRESET, c);
            });
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.bp_tyres_custom", "vopt_customs_wheels", "vopt.bulletproof_tyres", "vopt.bulletproof_tyres_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return bulletproof_tyres_ ? 1.f : 0.f; },
        [this](float v) {
            bulletproof_tyres_ = v > 0.5f;
            dirty_tyres_ = true;
            if (!fibers_) return;
            fibers_->spawn_job("veh_bp_tyre", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext c{};
                c.push_handle(veh);
                c.push_bool(!bulletproof_tyres_);
                inv_->invoke_guarded(nat::SET_TYRES_CAN_BURST, c);
                for (int32_t w = 0; w < 8; ++w) {
                    rage::NativeCallContext wc{};
                    wc.push_handle(veh);
                    wc.push_i32(w);
                    wc.push_bool(bulletproof_tyres_);
                    inv_->invoke_guarded(nat::SET_VEHICLE_TYRE_BULLETPROOF, wc);
                }
            });
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.wheels_break", "vopt_customs_wheels", "vopt.customs.wheels_break", "vopt.customs.wheels_break_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return wheels_can_break_ ? 1.f : 0.f; },
        [this](float v) {
            wheels_can_break_ = v > 0.5f;
            if (!fibers_) return;
            fibers_->spawn_job("veh_wheels_break", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext c{};
                c.push_handle(veh);
                c.push_bool(wheels_can_break_);
                inv_->invoke_guarded(nat::SET_VEHICLE_WHEELS_CAN_BREAK, c);
            });
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.window_tint", "vopt_customs_wheels", "vopt.customs.window_tint", "vopt.customs.window_tint_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 4.f, 1.f, "",
        [this]() { return static_cast<float>(window_tint_idx_); },
        [this](float v) {
            window_tint_idx_ = wrap_idx(v, static_cast<int>(kTintLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_WINDOW_TINT"), "MOD_WINDOW_TINT", window_tint_idx_);
        },
        {}, [this]() { return std::string(kTintLabels[static_cast<size_t>(window_tint_idx_)]); }, ""});

    reg_->register_item({"vopt.customs.neon", "vopt_customs_wheels", "vopt.customs.neon", "vopt.customs.neon_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return neon_enabled_ ? 1.f : 0.f; },
        [this](float v) {
            neon_enabled_ = v > 0.5f;
            if (!fibers_) return;
            fibers_->spawn_job("veh_neon_toggle", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext c{};
                c.push_handle(veh);
                c.push_bool(!neon_enabled_);
                inv_->invoke_guarded(nat::SUPPRESS_NEONS_ON_VEHICLE, c);
                if (neon_enabled_ && last_scanned_veh_.lo == veh.lo &&
                    !find_discovered_slot(hash::joaat32("MOD_NEON"), "MOD_NEON") && ui_) {
                    ui_->push_toast(i18n::tr("vopt.customs.neon"), "No underglow mod slot on this vehicle", render::ToastSeverity::Info);
                }
            });
            apply_mod_slot_or_perf(hash::joaat32("MOD_NEON"), "MOD_NEON", neon_enabled_ ? (neon_color_idx_ + 1) : 0);
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.neon_color", "vopt_customs_wheels", "vopt.customs.neon_color", "vopt.customs.neon_color_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 7.f, 1.f, "",
        [this]() { return static_cast<float>(neon_color_idx_); },
        [this](float v) {
            neon_color_idx_ = wrap_idx(v, static_cast<int>(kNeonLabels.size()));
            if (neon_enabled_) apply_mod_slot_or_perf(hash::joaat32("MOD_NEON"), "MOD_NEON", neon_color_idx_ + 1);
        },
        {}, [this]() { return std::string(kNeonLabels[static_cast<size_t>(neon_color_idx_)]); }, ""});

    reg_->register_item({"vopt.customs.xenon", "vopt_customs_wheels", "vopt.customs.xenon", "vopt.customs.xenon_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 5.f, 1.f, "",
        [this]() { return static_cast<float>(xenon_mode_); },
        [this](float v) {
            xenon_mode_ = wrap_idx(v, static_cast<int>(kXenonLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_XENON"), "MOD_XENON", xenon_mode_);
        },
        {}, [this]() { return std::string(kXenonLabels[static_cast<size_t>(xenon_mode_)]); }, ""});

    reg_->register_item({"vopt.customs.horn", "vopt_customs_wheels", "vopt.customs.horn", "vopt.customs.horn_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 5.f, 1.f, "",
        [this]() { return static_cast<float>(horn_mode_); },
        [this](float v) {
            horn_mode_ = wrap_idx(v, static_cast<int>(kHornLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_HORNS"), "MOD_HORNS", horn_mode_);
        },
        {}, [this]() { return std::string(kHornLabels[static_cast<size_t>(horn_mode_)]); }, ""});

    reg_->register_item({"vopt.customs.reset_plate", "vopt_customs_wheels", "vopt.customs.reset_plate", "vopt.customs.reset_plate_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (!fibers_) return;
            fibers_->spawn_job("veh_reset_plate", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext c{};
                c.push_handle(veh);
                inv_->invoke_guarded(nat::RESET_VEHICLE_PLATE_TEXT, c);
                if (ui_) ui_->push_toast(i18n::tr("vopt.customs.wheels_sub"), i18n::tr("vopt.customs.reset_plate"), render::ToastSeverity::Info);
            });
        }, {}, ""});

    for (size_t i = 0; i < extras_.size(); ++i) {
        const std::string id = "vopt.customs.extra_" + std::to_string(i + 1);
        const std::string key = "Vehicle Extra " + std::to_string(i + 1);
        reg_->register_item({id, "vopt_customs_wheels", key, "vopt.customs.extra_desc",
            FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
            [this, i]() { return extras_[i] ? 1.f : 0.f; },
            [this, i](float v) {
                extras_[i] = v > 0.5f;
                const std::string slot_nm = "MOD_EXTRA_" + std::to_string(i + 1);
                apply_mod_slot_or_perf(hash::joaat32(slot_nm), slot_nm.c_str(), extras_[i] ? 1 : 0);
            }, {}, {}, ""});
    }

    // 5) Dynamic RAGE9 Slot Browser
    reg_->register_item({"vopt.customs.slots_scan", "vopt_customs_slots", "vopt.customs.scan", "vopt.customs.scan_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { scan_current_vehicle_slots(); },
        [this]() { return std::to_string(discovered_slots_.size()) + " slots"; }, ""});

    reg_->register_dynamic_page("vopt_customs_slots", [this]() -> std::vector<FeatureItem> {
        std::vector<FeatureItem> out;
        for (size_t i = 0; i < discovered_slots_.size(); ++i) {
            const auto& sl = discovered_slots_[i];
            FeatureItem it;
            it.id = "vopt.customs.dyn_slot_" + std::to_string(i);
            it.page_id = "vopt_customs_slots";
            it.label_key = sl.label;
            it.desc_key = "vopt.customs.dyn_slot_desc";
            it.kind = FeatureKind::EnumCycle;
            it.min_val = -1.f;
            it.max_val = static_cast<float>(std::max<int>(0, static_cast<int>(sl.item_hashes.size()) - 1));
            it.step_val = 1.f;
            it.getter = [this, i]() {
                return (i < discovered_slots_.size()) ? static_cast<float>(discovered_slots_[i].selected_index) : -1.f;
            };
            it.setter = [this, i](float v) {
                if (i >= discovered_slots_.size()) return;
                const int total = static_cast<int>(discovered_slots_[i].item_hashes.size()) + 1; // +1 for Stock (-1)
                const int next_shifted = wrap_idx(v + 1.0f, total);
                const int delta = (next_shifted - 1) - discovered_slots_[i].selected_index;
                cycle_discovered_slot(i, delta);
            };
            it.dynamic_label = [this, i]() -> std::string {
                if (i >= discovered_slots_.size()) return "Stock";
                const int sel = discovered_slots_[i].selected_index;
                if (sel < 0) return "Stock";
                char b[32]{};
                std::snprintf(b, sizeof(b), "%d / %zu", sel + 1, discovered_slots_[i].item_hashes.size());
                return b;
            };
            out.push_back(std::move(it));
        }
        return out;
    });

    reg_->register_item({"vopt.repair", "veh_options", "vopt.repair", "vopt.repair_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { repair_current_vehicle(); }, {}, ""});

    reg_->register_item({"vopt.wash", "veh_options", "vopt.wash", "vopt.wash_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { wash_current_vehicle(); }, {}, ""});

    reg_->register_item({"vopt.flip", "veh_options", "vopt.flip", "vopt.flip_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { flip_current_vehicle(); }, {}, ""});

    reg_->register_item({"vopt.remove_tracker", "veh_options", "vopt.remove_tracker", "vopt.remove_tracker_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { remove_tracker(); }, {}, ""});

    reg_->register_item({"vopt.claim_ownership", "veh_options", "vopt.claim_ownership", "vopt.claim_ownership_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { claim_ownership(); }, {}, ""});

    reg_->register_item({"vopt.god_mode", "veh_options", "vopt.god_mode", "vopt.god_mode_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return veh_god_mode_ ? 1.f : 0.f; },
        [this](float v) { veh_god_mode_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.bulletproof_tyres", "veh_options", "vopt.bulletproof_tyres", "vopt.bulletproof_tyres_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return bulletproof_tyres_ ? 1.f : 0.f; },
        [this](float v) { bulletproof_tyres_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.auto_flip", "veh_options", "vopt.auto_flip", "vopt.auto_flip_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return auto_flip_ ? 1.f : 0.f; },
        [this](float v) { auto_flip_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.inf_fuel_nitro", "veh_options", "vopt.inf_fuel_nitro", "vopt.inf_fuel_nitro_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return infinite_fuel_nitro_ ? 1.f : 0.f; },
        [this](float v) { infinite_fuel_nitro_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.horn_boost", "veh_options", "vopt.horn_boost", "vopt.horn_boost_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return horn_boost_ ? 1.f : 0.f; },
        [this](float v) { horn_boost_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.horn_boost_speed", "veh_options", "vopt.horn_boost_speed", "vopt.horn_boost_speed_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 20.f, 140.f, 5.f, "%.0f m/s",
        [this]() { return horn_boost_speed_; },
        [this](float v) { horn_boost_speed_ = std::clamp(v, 20.f, 140.f); }, {}, {}, ""});

    reg_->register_item({"vopt.siren", "veh_options", "vopt.siren", "vopt.siren_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return siren_active_ ? 1.f : 0.f; },
        [this](float v) { siren_active_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.lock_doors", "veh_options", "vopt.lock_doors", "vopt.lock_doors_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return doors_locked_ ? 1.f : 0.f; },
        [this](float v) { doors_locked_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.lights", "veh_options", "vopt.lights", "vopt.lights_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 2.f, 1.f, "",
        [this]() { return static_cast<float>(headlight_mode_); },
        [this](float v) {
            headlight_mode_ = ((static_cast<int>(std::lround(v)) % 3) + 3) % 3;
            if (!fibers_) return;
            fibers_->spawn_job("veh_lights", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext c{};
                c.push_handle(veh);
                c.push_i32(headlight_mode_); // 0 auto, 1 off, 2 on
                inv_->invoke_guarded(nat::SET_VEHICLE_LIGHTS, c);
            });
        },
        {},
        [this]() { return std::string(kLightLabels[static_cast<size_t>(headlight_mode_)]); },
        ""});

    reg_->register_item({"vopt.delete", "veh_options", "vopt.delete", "vopt.delete_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (!fibers_ || (online_ && online_->is_blocked())) return;
            fibers_->spawn_job("veh_delete", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext d{};
                d.push_handle(veh);
                inv_->invoke_guarded(nat::DELETE_VEHICLE, d);
                if (ui_) ui_->push_toast(i18n::tr("menu.veh_options"), i18n::tr("vopt.delete"), render::ToastSeverity::Info);
            });
        }, {}, ""});

    // Performance, Cruise Control & Speedometer
    reg_->register_item({"vopt.power_mult", "vopt_perf", "vopt.power_mult", "vopt.power_mult_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 1.f, 5.f, 0.25f, "%.2fx",
        [this]() { return power_mult_; },
        [this](float v) { power_mult_ = std::clamp(v, 1.f, 5.f); dirty_power_ = true; }, {}, {}, ""});

    reg_->register_item({"vopt.top_speed_pct", "vopt_perf", "vopt.top_speed_pct", "vopt.top_speed_pct_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 0.f, 200.f, 10.f, "+%.0f%%",
        [this]() { return top_speed_pct_; },
        [this](float v) { top_speed_pct_ = std::clamp(v, 0.f, 200.f); dirty_top_speed_ = true; }, {}, {}, ""});

    reg_->register_item({"vopt.no_deform", "vopt_perf", "vopt.no_deform", "vopt.no_deform_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return no_deformation_ ? 1.f : 0.f; },
        [this](float v) { no_deformation_ = v > 0.5f; dirty_deform_ = true; }, {}, {}, ""});

    reg_->register_item({"vopt.zero_gravity", "vopt_perf", "vopt.zero_gravity", "vopt.zero_gravity_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return zero_gravity_ ? 1.f : 0.f; },
        [this](float v) { zero_gravity_ = v > 0.5f; dirty_gravity_ = true; }, {}, {}, ""});

    reg_->register_item({"vopt.strong_chassis", "vopt_perf", "vopt.strong_chassis", "vopt.strong_chassis_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return strong_chassis_ ? 1.f : 0.f; },
        [this](float v) { strong_chassis_ = v > 0.5f; dirty_strong_ = true; }, {}, {}, ""});

    reg_->register_item({"vopt.cruise", "vopt_perf", "vopt.cruise", "vopt.cruise_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return cruise_active_ ? 1.f : 0.f; },
        [this](float v) { cruise_active_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.cruise_speed", "vopt_perf", "vopt.cruise_speed", "vopt.cruise_speed_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 20.f, 280.f, 10.f, "%.0f km/h",
        [this]() { return cruise_target_kmh_; },
        [this](float v) { cruise_target_kmh_ = std::clamp(v, 20.f, 280.f); }, {}, {}, ""});

    reg_->register_item({"vopt.speedometer", "vopt_perf", "vopt.speedometer", "vopt.speedometer_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return speedometer_on_ ? 1.f : 0.f; },
        [this](float v) { speedometer_on_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"vopt.speed_unit", "vopt_perf", "vopt.speed_unit", "vopt.speed_unit_desc",
        FeatureKind::EnumCycle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return use_mph_ ? 1.f : 0.f; },
        [this](float v) { use_mph_ = (static_cast<int>(std::lround(v)) % 2) != 0; },
        {},
        [this]() { return std::string(kSpeedUnitLabels[use_mph_ ? 1 : 0]); },
        ""});

    // Doors & Indicators submenu
    struct DoorDef { int idx; const char* id; const char* key; };
    constexpr DoorDef kDoors[6] = {
        {0, "vopt.door_fl", "vopt.door_fl"},
        {1, "vopt.door_fr", "vopt.door_fr"},
        {2, "vopt.door_rl", "vopt.door_rl"},
        {3, "vopt.door_rr", "vopt.door_rr"},
        {4, "vopt.door_hood", "vopt.door_hood"},
        {5, "vopt.door_trunk", "vopt.door_trunk"},
    };
    for (const auto& d : kDoors) {
        reg_->register_item({d.id, "vopt_doors", d.key, "vopt.door_desc",
            FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
            [this, idx = d.idx](uint64_t) { toggle_door(idx); }, {}, ""});
    }
    reg_->register_item({"vopt.doors_shut_all", "vopt_doors", "vopt.doors_shut_all", "vopt.doors_shut_all_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) { shut_all_doors(); }, {}, ""});

    reg_->register_item({"vopt.interior_light", "vopt_doors", "vopt.interior_light", "vopt.interior_light_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return interior_light_ ? 1.f : 0.f; },
        [this](float v) {
            interior_light_ = v > 0.5f;
            if (!fibers_) return;
            fibers_->spawn_job("veh_int_light", [this]() {
                const auto veh = current_vehicle();
                if (!veh.valid()) return;
                rage::NativeCallContext c{};
                c.push_handle(veh);
                c.push_bool(interior_light_);
                inv_->invoke_guarded(nat::SET_VEH_INTERIOR_LIGHT, c);
            });
        }, {}, {}, ""});

    reg_->register_item({"vopt.hazards", "vopt_doors", "vopt.hazards", "vopt.hazards_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return hazard_lights_ ? 1.f : 0.f; },
        [this](float v) { hazard_lights_ = v > 0.5f; dirty_hazards_ = true; }, {}, {}, ""});

    reg_->register_item({"vopt.mute_sirens", "vopt_doors", "vopt.mute_sirens", "vopt.mute_sirens_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return mute_sirens_ ? 1.f : 0.f; },
        [this](float v) { mute_sirens_ = v > 0.5f; dirty_mute_siren_ = true; }, {}, {}, ""});
}

rage::EntityHandle VehicleOptionsModule::current_vehicle() noexcept {
    if (!inv_) return {};
    rage::NativeCallContext pc{};
    if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) return {};
    const auto ped = pc.result_handle();
    if (!ped.valid()) return {};
    rage::NativeCallContext vc{};
    vc.push_handle(ped);
    vc.push_bool(false);
    if (!inv_->invoke_guarded(nat::GET_VEHICLE_PED_IS_USING, vc)) return {};
    const auto veh = vc.result_handle();
    if (!veh.valid()) return {};
    rage::NativeCallContext ex{};
    ex.push_handle(veh);
    if (!inv_->invoke_guarded(nat::DOES_ENTITY_EXIST, ex) || !ex.result_bool()) return {};
    return veh;
}

void VehicleOptionsModule::repair_current_vehicle() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_repair", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext fx{};
        fx.push_handle(veh);
        inv_->invoke_guarded(nat::SET_VEHICLE_FIXED, fx);

        for (uint64_t h : {nat::SET_VEH_ENGINE_HEALTH, nat::SET_VEH_BODY_HEALTH, nat::SET_VEH_PETROL_HEALTH}) {
            rage::NativeCallContext c{};
            c.push_handle(veh);
            c.push_f32(1.0f); // GTA VI uses normalized 0.0..1.0
            inv_->invoke_guarded(h, c);
        }
        rage::NativeCallContext eng{};
        eng.push_handle(veh);
        eng.push_bool(true);
        eng.push_bool(true);
        eng.push_bool(false);
        inv_->invoke_guarded(nat::SET_VEHICLE_ENGINE_ON, eng);
        if (ui_) ui_->push_toast(i18n::tr("menu.veh_options"), i18n::tr("vopt.repair"), render::ToastSeverity::Success);
    });
}

void VehicleOptionsModule::wash_current_vehicle() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_wash", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_f32(0.0f);
        inv_->invoke_guarded(nat::SET_VEHICLE_DIRT_LEVEL, c);
        if (ui_) ui_->push_toast(i18n::tr("menu.veh_options"), i18n::tr("vopt.wash"), render::ToastSeverity::Success);
    });
}

void VehicleOptionsModule::flip_current_vehicle() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_flip", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_bool(true);
        c.push_i32(0);
        c.push_bool(false);
        inv_->invoke_guarded(nat::SET_VEH_ON_GROUND, c);
    });
}

int VehicleOptionsModule::strip_tracker_only(rage::NativeInvoker* inv, rage::EntityHandle veh) noexcept {
    if (!inv || !veh.valid()) return 0;

    {
        rage::NativeCallContext al{};
        al.push_handle(veh);
        al.push_bool(false);
        inv->invoke_guarded(nat::SET_VEHICLE_ALARM, al);
    }
    {
        rage::NativeCallContext mk{};
        mk.push_handle(veh);
        mk.push_i32(0);
        inv->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);
    }

    const std::array<uint32_t, 5> tracker_slots{{
        hash::joaat32("tracker"),
        hash::joaat32("MOD_TRACKER"),
        hash::joaat32("SLOT_TRACKER"),
        hash::joaat32("ANTI_THEFT"),
        hash::joaat32("TRACKING_DEVICE"),
    }};

    const std::array<uint32_t, 5> known_tracker_items{{
        hash::joaat32("integrated_tracker"),
        hash::joaat32("advanced_tracker"),
        hash::joaat32("military_tracker"),
        hash::joaat32("tracker"),
        hash::joaat32("anti_theft_tracker"),
    }};

    int removed = 0;
    auto remove_item = [&](uint32_t item_hash) {
        if (item_hash == 0) return;
        rage::NativeCallContext rm{};
        rm.push_handle(veh);
        rm.push_u32(item_hash);
        inv->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
        ++removed;
    };

    for (uint32_t slot_hash : tracker_slots) {
        rage::NativeCallContext cur{};
        cur.push_handle(veh);
        cur.push_u32(slot_hash);
        if (inv->invoke_guarded(nat::GET_CURRENT_MOD_ITEM_IN_SLOT, cur)) {
            const uint32_t cur_item = cur.result_u32();
            if (cur_item != 0) remove_item(cur_item);
        }
    }
    for (uint32_t item_hash : known_tracker_items) {
        rage::NativeCallContext chk{};
        chk.push_handle(veh);
        chk.push_u32(item_hash);
        const bool present = inv->invoke_guarded(nat::IS_MOD_INSTALLED_ON_VEHICLE, chk) && chk.result_bool();
        if (present || removed == 0) {
            rage::NativeCallContext rm{};
            rm.push_handle(veh);
            rm.push_u32(item_hash);
            inv->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
            if (present) ++removed;
        }
    }

    NVI_LOG_INFO("VehicleTracker: stripped %d tracker item(s) veh=0x%llX",
                 removed, static_cast<unsigned long long>(veh.lo));
    return removed;
}

void VehicleOptionsModule::claim_vehicle_ownership(
    rage::NativeInvoker* inv,
    rage::EntityHandle veh,
    rage::EntityHandle ped,
    bool unlock_doors) noexcept {
    if (!inv || !veh.valid()) return;

    auto set_veh_bool = [&](uint64_t h, bool val) {
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_bool(val);
        inv->invoke_guarded(h, c);
    };

    if (unlock_doors) {
        rage::NativeCallContext l1{};
        l1.push_handle(veh);
        l1.push_i32(1);
        inv->invoke_guarded(nat::SET_VEHICLE_DOORS_LOCKED, l1);

        set_veh_bool(nat::SET_VEHICLE_LOCKED_ALL, false);
        if (ped.valid()) {
            rage::NativeCallContext l2{};
            l2.push_handle(veh);
            l2.push_handle(ped);
            l2.push_bool(false);
            inv->invoke_guarded(nat::SET_VEHICLE_LOCKED_PED, l2);
        }
        set_veh_bool(nat::SET_VEHICLE_NEEDS_HOTWIRE, false);
        set_veh_bool(nat::SET_VEHICLE_NEEDS_KEYS, false);
        set_veh_bool(nat::SET_VEHICLE_NEVER_UNLOCKS, false);
    }

    set_veh_bool(nat::SET_VEHICLE_IS_STOLEN, false);
    set_veh_bool(nat::SET_VEHICLE_OWNED_PLAYER, true);
    set_veh_bool(nat::SET_VEHICLE_CONSIDERED, true);
    set_veh_bool(nat::SET_VEHICLE_NO_STEAL_AMB, true);
    set_veh_bool(nat::SET_VEHICLE_WANTED_INF, false);
    {
        rage::NativeCallContext cl{};
        cl.push_handle(veh);
        inv->invoke_guarded(nat::CLEAR_VEH_ACCESS_FLAGS, cl);
    }

    bool still_stolen = false;
    {
        rage::NativeCallContext st{};
        st.push_handle(veh);
        if (inv->invoke_guarded(nat::IS_VEHICLE_STOLEN, st)) still_stolen = st.result_bool();
    }
    NVI_LOG_INFO("VehicleOwnership: claimed veh=0x%llX stolen=%d",
                 static_cast<unsigned long long>(veh.lo), still_stolen ? 1 : 0);
}

int VehicleOptionsModule::strip_tracker_and_claim(
    rage::NativeInvoker* inv,
    rage::EntityHandle veh,
    rage::EntityHandle ped,
    bool unlock_doors) noexcept {
    if (!inv || !veh.valid()) return 0;
    claim_vehicle_ownership(inv, veh, ped, unlock_doors);
    return strip_tracker_only(inv, veh);
}

void VehicleOptionsModule::remove_tracker() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_remove_tracker", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        const int removed = strip_tracker_only(inv_, veh);
        if (ui_) {
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "Removed %d tracker item(s)", removed);
            ui_->push_toast(i18n::tr("vopt.remove_tracker"), msg, render::ToastSeverity::Success);
        }
    });
}

void VehicleOptionsModule::claim_ownership() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_claim_ownership", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext pc{};
        rage::EntityHandle ped{};
        if (inv_->invoke_guarded(nat::PLAYER_PED_ID, pc)) ped = pc.result_handle();
        claim_vehicle_ownership(inv_, veh, ped, true);
        if (ui_) {
            ui_->push_toast(i18n::tr("vopt.claim_ownership"), "Vehicle marked owned & unlocked", render::ToastSeverity::Success);
        }
    });
}

void VehicleOptionsModule::toggle_door(int32_t door_idx) {
    if (!fibers_ || door_idx < 0 || door_idx >= 6 || (online_ && online_->is_blocked())) return;
    door_open_[door_idx] = !door_open_[door_idx];
    const bool open = door_open_[door_idx];
    fibers_->spawn_job("veh_door_toggle", [this, door_idx, open]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_i32(door_idx);
        if (open) {
            c.push_bool(false);
            c.push_bool(false);
            inv_->invoke_guarded(nat::SET_VEHICLE_DOOR_OPEN, c);
        } else {
            c.push_bool(false);
            inv_->invoke_guarded(nat::SET_VEHICLE_DOOR_SHUT, c);
        }
    });
}

void VehicleOptionsModule::shut_all_doors() {
    for (bool& b : door_open_) b = false;
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_doors_shut", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_bool(false);
        inv_->invoke_guarded(nat::SET_VEHICLE_DOORS_SHUT, c);
    });
}

const DiscoveredModSlot* VehicleOptionsModule::find_discovered_slot(
    uint32_t logical_slot, const char* slot_alias_base) const noexcept {
    for (const auto& sl : discovered_slots_) {
        if (sl.slot_hash == logical_slot ||
            (slot_alias_base && *slot_alias_base && match_slot_name(sl.slot_hash, slot_alias_base))) {
            return &sl;
        }
    }
    return nullptr;
}

void VehicleOptionsModule::apply_mod_slot_or_perf(uint32_t logical_slot, const char* slot_alias_base, int level_idx) {
    if (logical_slot == hash::joaat32("MOD_ENGINE")) {
        power_mult_ = std::max(1.0f, 1.0f + static_cast<float>(level_idx) * 0.15f);
        dirty_power_ = true;
    } else if (logical_slot == hash::joaat32("MOD_TRANSMISSION")) {
        top_speed_pct_ = static_cast<float>(level_idx) * 10.0f;
        dirty_top_speed_ = true;
    }

    if (!fibers_ || (online_ && online_->is_blocked())) return;
    const std::string alias_copy = slot_alias_base ? slot_alias_base : "";
    fibers_->spawn_job("veh_apply_mod", [this, logical_slot, alias_copy, level_idx]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;

        if (last_scanned_veh_.lo != veh.lo) {
            scan_vehicle_sync(veh, false);
        }

        rage::NativeCallContext mk{};
        mk.push_handle(veh);
        mk.push_i32(0);
        inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

        for (auto& sl : discovered_slots_) {
            const bool matched = (sl.slot_hash == logical_slot) ||
                                 (!alias_copy.empty() && match_slot_name(sl.slot_hash, alias_copy.c_str()));
            if (matched && !sl.item_hashes.empty()) {
                const int prev = sl.selected_index;
                if (prev >= 0 && static_cast<size_t>(prev) < sl.item_hashes.size()) {
                    rage::NativeCallContext rm{};
                    rm.push_handle(veh);
                    rm.push_u32(sl.item_hashes[static_cast<size_t>(prev)]);
                    inv_->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
                }
                if (level_idx <= 0) {
                    sl.selected_index = -1;
                    // Re-equip factory original item (e.g. Police car livery) when returning to 0/Original
                    if (sl.orig_item_hash != 0) {
                        rage::NativeCallContext pre{};
                        pre.push_u32(sl.orig_item_hash);
                        inv_->invoke_guarded(nat::PRELOAD_MOD_ITEM_ASSET, pre);
                        rage::NativeCallContext add{};
                        add.push_handle(veh);
                        add.push_u32(sl.orig_item_hash);
                        inv_->invoke_guarded(nat::ADD_MOD_ITEM_TO_VEHICLE, add);
                        for (size_t j = 0; j < sl.item_hashes.size(); ++j) {
                            if (sl.item_hashes[j] == sl.orig_item_hash) {
                                sl.selected_index = static_cast<int>(j);
                                break;
                            }
                        }
                    }
                } else {
                    const int target = std::clamp(level_idx - 1, 0, static_cast<int>(sl.item_hashes.size()) - 1);
                    sl.selected_index = target;
                    const uint32_t item_hash = sl.item_hashes[static_cast<size_t>(target)];
                    rage::NativeCallContext pre{};
                    pre.push_u32(item_hash);
                    inv_->invoke_guarded(nat::PRELOAD_MOD_ITEM_ASSET, pre);

                    rage::NativeCallContext add{};
                    add.push_handle(veh);
                    add.push_u32(item_hash);
                    inv_->invoke_guarded(nat::ADD_MOD_ITEM_TO_VEHICLE, add);
                }
                NVI_LOG_INFO("VehicleCustoms: slot=0x%08X (%s) -> level=%d",
                             sl.slot_hash, alias_copy.c_str(), level_idx);
                return;
            }
        }

        if (!alias_copy.empty() &&
            logical_slot != hash::joaat32("MOD_ENGINE") &&
            logical_slot != hash::joaat32("MOD_TRANSMISSION")) {
            NVI_LOG_INFO("VehicleCustoms: no exact slot hash match for %s (0x%08X) across %zu slots",
                         alias_copy.c_str(), logical_slot, discovered_slots_.size());
            if (ui_ && !discovered_slots_.empty()) {
                char msg[96]{};
                std::snprintf(msg, sizeof(msg), "Use Slot Browser (%zu slots)", discovered_slots_.size());
                ui_->push_toast(i18n::tr("vopt.customs_sub"), msg, render::ToastSeverity::Info);
            }
        }
    });
}

void VehicleOptionsModule::scan_vehicle_sync(rage::EntityHandle veh, bool show_toast) {
    discovered_slots_.clear();
    preset_hashes_.clear();
    preset_idx_ = -1;
    last_scanned_veh_ = veh;
    auto_scan_requested_veh_ = veh;

    if (!veh.valid() && (!inv_ || inv_->backend() != rage::InvokeBackend::MockPreview)) {
        if (show_toast && ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), "No active vehicle", render::ToastSeverity::Warn);
        return;
    }
    if (!inv_) return;

    rage::NativeCallContext mk{};
    mk.push_handle(veh);
    mk.push_i32(0);
    inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

    uint32_t model_hash = 0;
    {
        rage::NativeCallContext mc{};
        mc.push_handle(veh);
        if (inv_->invoke_guarded(nat::GET_ENTITY_MODEL, mc)) {
            model_hash = mc.result_u32();
        }
    }

    // Heap buffers (2048 qwords = 16 KiB) zero-initialized (buf[0] = 0).
    // Passing non-zero sentinel buf[0] faults 0xC0000005 inside RAGE9 1.0.2.1 Any* natives.
    constexpr size_t kHeapBufQwords = 2048;

    // Query native presets (with buf[0] = 0)
    {
        std::vector<uint64_t> presets_buf(kHeapBufQwords, 0);
        rage::NativeCallContext pr{};
        pr.push_handle(veh);
        pr.push_u64(reinterpret_cast<uint64_t>(presets_buf.data()));
        if (inv_->invoke_guarded(nat::GET_POSSIBLE_PRESETS_FOR_VEH, pr)) {
            NVI_LOG_INFO("VehicleScan raw presets(cap=0): w=[0x%llX, 0x%llX, 0x%llX, 0x%llX]",
                         presets_buf[0], presets_buf[1], presets_buf[2], presets_buf[3]);
            preset_hashes_ = parse_rage_u32_array(presets_buf.data(), presets_buf.size(), 0, "presets");
        }
    }

    // Query currently equipped mod items on vehicle
    std::vector<uint32_t> equipped_items;
    {
        std::vector<uint64_t> eq_buf(kHeapBufQwords, 0);
        rage::NativeCallContext eq{};
        eq.push_handle(veh);
        eq.push_u64(reinterpret_cast<uint64_t>(eq_buf.data()));
        if (inv_->invoke_guarded(nat::GET_MOD_ITEMS_ON_VEHICLE, eq)) {
            equipped_items = parse_rage_u32_array(eq_buf.data(), eq_buf.size(), 0, "equipped");
        }
    }

    // 1. Discover slots via _GET_MOD_SLOTS_FOR_VEHICLE
    std::vector<uint32_t> slot_hashes;
    {
        std::vector<uint64_t> slots_buf(kHeapBufQwords, 0);
        rage::NativeCallContext sc{};
        sc.push_handle(veh);
        sc.push_u64(reinterpret_cast<uint64_t>(slots_buf.data()));
        if (inv_->invoke_guarded(nat::GET_MOD_SLOTS_FOR_VEHICLE, sc)) {
            NVI_LOG_INFO("VehicleScan raw slots(cap=0): w=[0x%llX, 0x%llX, 0x%llX, 0x%llX]",
                         slots_buf[0], slots_buf[1], slots_buf[2], slots_buf[3]);
            slot_hashes = parse_rage_u32_array(slots_buf.data(), slots_buf.size(), 0, "slots");
        }
    }

    auto collect_items_for_slot = [&](uint32_t slot_hash, bool log_sample) -> std::vector<uint32_t> {
        std::vector<uint64_t> items_buf(kHeapBufQwords, 0);
        std::vector<uint64_t> aux_buf(kHeapBufQwords, 0);
        std::vector<uint32_t> items;

        // 1a. Prefer vehicle-specific slot items first (avoids 1,700+ global cross-model parts)
        if (model_hash != 0) {
            rage::NativeCallContext im{};
            im.push_u32(model_hash);
            im.push_u32(slot_hash);
            im.push_u64(reinterpret_cast<uint64_t>(items_buf.data()));
            if (inv_->invoke_guarded(nat::GET_VEHICLE_MODEL_SLOT_ITEMS, im)) {
                items = parse_rage_u32_array(items_buf.data(), items_buf.size(), 0, log_sample ? "model_slot_items" : nullptr);
            }
        }
        // 1b. Per-vehicle active/available slot items
        if (items.empty()) {
            std::fill(items_buf.begin(), items_buf.end(), 0ULL);
            rage::NativeCallContext ic2{};
            ic2.push_handle(veh);
            ic2.push_u32(slot_hash);
            ic2.push_u64(reinterpret_cast<uint64_t>(items_buf.data()));
            if (inv_->invoke_guarded(nat::GET_MOD_ITEMS_IN_SLOT_ON_VEH, ic2)) {
                items = parse_rage_u32_array(items_buf.data(), items_buf.size(), 0, log_sample ? "slot_items_veh" : nullptr);
            }
        }
        // 1c. Global fallback (used e.g. for purchasable paints)
        if (items.empty()) {
            std::fill(items_buf.begin(), items_buf.end(), 0ULL);
            rage::NativeCallContext ic{};
            ic.push_handle(veh);
            ic.push_u32(slot_hash);
            ic.push_u64(reinterpret_cast<uint64_t>(items_buf.data()));
            ic.push_u64(reinterpret_cast<uint64_t>(aux_buf.data()));
            if (inv_->invoke_guarded(nat::GET_MOD_ITEMS_FOR_SLOT, ic)) {
                items = parse_rage_u32_array(items_buf.data(), items_buf.size(), 0, log_sample ? "slot_items" : nullptr);
                if (items.empty()) {
                    items = parse_rage_u32_array(aux_buf.data(), aux_buf.size(), 0, log_sample ? "slot_aux" : nullptr);
                }
            }
        }
        return items;
    };

    bool logged_slot_sample = false;
    for (uint32_t slot_hash : slot_hashes) {
        if (slot_hash == 0) continue;
        DiscoveredModSlot sl;
        sl.slot_hash = slot_hash;
        sl.item_hashes = collect_items_for_slot(slot_hash, !logged_slot_sample);
        if (!sl.item_hashes.empty()) {
            logged_slot_sample = true;
            discovered_slots_.push_back(std::move(sl));
        }
    }

    // 2. Always query _GET_MOD_KIT_ITEMS as well and merge by _GET_VEHICLE_MOD_ITEM_SLOT
    {
        std::vector<uint64_t> kit_buf(kHeapBufQwords, 0);
        rage::NativeCallContext kc{};
        kc.push_handle(veh);
        kc.push_u64(reinterpret_cast<uint64_t>(kit_buf.data()));
        if (inv_->invoke_guarded(nat::GET_MOD_KIT_ITEMS, kc)) {
            const auto kit_items = parse_rage_u32_array(kit_buf.data(), kit_buf.size(), 0, "kit");
            NVI_LOG_INFO("VehicleScan raw kit(cap=0): ret=%d parsed=%zu w=[0x%llX, 0x%llX, 0x%llX, 0x%llX]",
                         kc.result_bool() ? 1 : 0, kit_items.size(), kit_buf[0], kit_buf[1], kit_buf[2], kit_buf[3]);
            for (uint32_t item_hash : kit_items) {
                rage::NativeCallContext gs{};
                gs.push_u32(item_hash);
                uint32_t s_hash = 0;
                if (inv_->invoke_guarded(nat::GET_VEHICLE_MOD_ITEM_SLOT, gs)) {
                    s_hash = gs.result_u32();
                }
                if (s_hash == 0 || s_hash == kNullModSentinel) continue;
                auto it = std::find_if(discovered_slots_.begin(), discovered_slots_.end(),
                    [s_hash](const DiscoveredModSlot& s) { return s.slot_hash == s_hash; });
                if (it == discovered_slots_.end()) {
                    DiscoveredModSlot ns;
                    ns.slot_hash = s_hash;
                    ns.item_hashes.push_back(item_hash);
                    discovered_slots_.push_back(std::move(ns));
                } else if (std::find(it->item_hashes.begin(), it->item_hashes.end(), item_hash) == it->item_hashes.end()) {
                    it->item_hashes.push_back(item_hash);
                }
            }
        }
    }

    // 3. Enrich each discovered slot with category, current item, paint RGB table, and readable label
    int paint_slot_ordinal = 0;
    for (auto& sl : discovered_slots_) {
        {
            rage::NativeCallContext cat{};
            cat.push_u32(sl.item_hashes[0]);
            if (inv_->invoke_guarded(nat::GET_VEHICLE_MOD_CATEGORY, cat)) {
                sl.category = cat.result_i32();
            }
        }
        {
            rage::NativeCallContext cur{};
            cur.push_handle(veh);
            cur.push_u32(sl.slot_hash);
            if (inv_->invoke_guarded(nat::GET_CURRENT_MOD_ITEM_IN_SLOT, cur)) {
                const uint32_t v = cur.result_u32();
                sl.orig_item_hash = (v == kNullModSentinel) ? 0U : v;
            }
        }
        if (sl.orig_item_hash == 0) {
            for (uint32_t eq : equipped_items) {
                if (eq != kNullModSentinel &&
                    std::find(sl.item_hashes.begin(), sl.item_hashes.end(), eq) != sl.item_hashes.end()) {
                    sl.orig_item_hash = eq;
                    break;
                }
            }
        }
        if (sl.orig_item_hash != 0) {
            if (std::find(sl.item_hashes.begin(), sl.item_hashes.end(), sl.orig_item_hash) == sl.item_hashes.end()) {
                sl.item_hashes.insert(sl.item_hashes.begin(), sl.orig_item_hash);
            }
            for (size_t j = 0; j < sl.item_hashes.size(); ++j) {
                if (sl.item_hashes[j] == sl.orig_item_hash) {
                    sl.selected_index = static_cast<int>(j);
                    break;
                }
            }
        }

        // Probe up to 6 items + midpoint safely with all 4 args (itemHash, &r, &g, &b) for paint RGB
        const size_t probe_n = std::min<size_t>(sl.item_hashes.size(), 6);
        auto probe_paint_item = [&](uint32_t item_hash) -> bool {
            int32_t r = 0, g = 0, b = 0;
            rage::NativeCallContext pr{};
            pr.push_u32(item_hash);
            pr.push_u64(reinterpret_cast<uint64_t>(&r));
            pr.push_u64(reinterpret_cast<uint64_t>(&g));
            pr.push_u64(reinterpret_cast<uint64_t>(&b));
            return inv_->invoke_guarded(nat::GET_PURCHASABLE_PAINT_RGB, pr) && pr.result_bool();
        };
        for (size_t k = 0; k < probe_n; ++k) {
            if (probe_paint_item(sl.item_hashes[k])) {
                sl.is_paint = true;
                break;
            }
        }
        if (!sl.is_paint && sl.item_hashes.size() > 6) {
            sl.is_paint = probe_paint_item(sl.item_hashes[sl.item_hashes.size() / 2]);
        }
        if (sl.is_paint) {
            sl.paints.reserve(sl.item_hashes.size());
            for (uint32_t ih : sl.item_hashes) {
                int32_t r = 0, g = 0, b = 0;
                rage::NativeCallContext pr{};
                pr.push_u32(ih);
                pr.push_u64(reinterpret_cast<uint64_t>(&r));
                pr.push_u64(reinterpret_cast<uint64_t>(&g));
                pr.push_u64(reinterpret_cast<uint64_t>(&b));
                if (inv_->invoke_guarded(nat::GET_PURCHASABLE_PAINT_RGB, pr) && pr.result_bool()) {
                    sl.paints.push_back(PaintModItem{ih, r, g, b});
                }
            }
        }

        char lbl[64]{};
        if (sl.is_paint) {
            const char* ptype = (paint_slot_ordinal == 0) ? "Primary"
                              : (paint_slot_ordinal == 1) ? "Secondary" : "Accent";
            std::snprintf(lbl, sizeof(lbl), "Paint %s (%zu)", ptype, sl.item_hashes.size());
            ++paint_slot_ordinal;
        } else {
            const char* known_name = nullptr;
            for (const auto& bs : kBodySlots) {
                if (match_slot_name(sl.slot_hash, bs.slot_name)) {
                    known_name = bs.slot_name;
                    break;
                }
            }
            if (known_name) {
                std::snprintf(lbl, sizeof(lbl), "%s (%zu)", known_name, sl.item_hashes.size());
            } else {
                std::snprintf(lbl, sizeof(lbl), "Slot 0x%08X [cat %d] (%zu)",
                              sl.slot_hash, sl.category, sl.item_hashes.size());
            }
        }
        sl.label = lbl;

        NVI_LOG_INFO("VehicleScan: slot=0x%08X cat=%d paint=%d items=%zu orig=0x%08X (%s)",
                     sl.slot_hash, sl.category, sl.is_paint ? 1 : 0,
                     sl.item_hashes.size(), sl.orig_item_hash, sl.label.c_str());
    }

    // Filter out non-customizable 1-item slots so Slot Browser only lists changeable parts/paints
    discovered_slots_.erase(
        std::remove_if(discovered_slots_.begin(), discovered_slots_.end(),
            [](const DiscoveredModSlot& sl) {
                return sl.item_hashes.size() < 2U;
            }),
        discovered_slots_.end());

    // Sort main paints (by palette size) and named customization slots first in Slot Browser
    std::stable_sort(discovered_slots_.begin(), discovered_slots_.end(),
        [](const DiscoveredModSlot& a, const DiscoveredModSlot& b) {
            const int wa = a.is_paint ? 2 : (a.label.rfind("Slot 0x", 0) == 0 ? 0 : 1);
            const int wb = b.is_paint ? 2 : (b.label.rfind("Slot 0x", 0) == 0 ? 0 : 1);
            if (wa != wb) return wa > wb;
            return a.item_hashes.size() > b.item_hashes.size();
        });

    NVI_LOG_INFO("VehicleScan: total slots=%zu, paint_slots=%d, presets=%zu",
                 discovered_slots_.size(), paint_slot_ordinal, preset_hashes_.size());

    if (show_toast && ui_) {
        ui_->push_toast(i18n::tr("vopt.customs_sub"),
                        "Scanned " + std::to_string(discovered_slots_.size()) + " slots, " +
                        std::to_string(preset_hashes_.size()) + " presets",
                        discovered_slots_.empty() ? render::ToastSeverity::Warn : render::ToastSeverity::Success);
    }
}

void VehicleOptionsModule::scan_current_vehicle_slots() {
    auto run_scan = [this]() {
        scan_vehicle_sync(current_vehicle(), true);
    };

    if (fibers_) {
        fibers_->spawn_job("veh_scan_slots", std::move(run_scan));
    } else {
        run_scan();
    }
}

void VehicleOptionsModule::cycle_vehicle_preset(int dir) {
    auto run_preset = [this, dir]() {
        const auto veh = current_vehicle();
        if (!veh.valid() && (!inv_ || inv_->backend() != rage::InvokeBackend::MockPreview)) return;
        if (last_scanned_veh_.lo != veh.lo) {
            scan_vehicle_sync(veh, false);
        }
        if (preset_hashes_.empty()) {
            if (ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), "No presets for this vehicle", render::ToastSeverity::Info);
            return;
        }
        const int n = static_cast<int>(preset_hashes_.size());
        preset_idx_ = ((preset_idx_ + dir) % n + n) % n;
        const uint32_t preset_hash = preset_hashes_[static_cast<size_t>(preset_idx_)];
        rage::NativeCallContext ap{};
        ap.push_handle(veh);
        ap.push_u32(preset_hash);
        inv_->invoke_guarded(nat::APPLY_VEHICLE_PRESET_BY_HASH, ap);
        if (ui_) {
            char msg[64]{};
            std::snprintf(msg, sizeof(msg), "Preset %d / %d (0x%08X)", preset_idx_ + 1, n, preset_hash);
            ui_->push_toast(i18n::tr("vopt.customs_sub"), msg, render::ToastSeverity::Success);
        }
    };
    if (fibers_) {
        fibers_->spawn_job("veh_cycle_preset", std::move(run_preset));
    } else {
        run_preset();
    }
}

void VehicleOptionsModule::cycle_discovered_slot(size_t slot_idx, int dir) {
    if (slot_idx >= discovered_slots_.size()) return;
    auto& sl = discovered_slots_[slot_idx];
    const int n = static_cast<int>(sl.item_hashes.size());
    if (n <= 0) return;
    const int prev = sl.selected_index;
    const int total = n + 1;
    int next_shifted = ((prev + 1 + dir) % total + total) % total;
    sl.selected_index = next_shifted - 1;

    if (!fibers_ || (online_ && online_->is_blocked())) return;
    const uint32_t slot_hash = sl.slot_hash;
    const uint32_t remove_hash = (prev >= 0 && prev < n) ? sl.item_hashes[static_cast<size_t>(prev)] : 0u;
    uint32_t add_hash = (sl.selected_index >= 0 && sl.selected_index < n) ? sl.item_hashes[static_cast<size_t>(sl.selected_index)] : 0u;
    if (add_hash == 0 && sl.orig_item_hash != 0) {
        add_hash = sl.orig_item_hash;
    }
    fibers_->spawn_job("veh_dyn_mod", [this, slot_hash, remove_hash, add_hash]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext mk{};
        mk.push_handle(veh);
        mk.push_i32(0);
        inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

        if (remove_hash != 0) {
            rage::NativeCallContext rm{};
            rm.push_handle(veh);
            rm.push_u32(remove_hash);
            inv_->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
        }
        if (add_hash != 0) {
            rage::NativeCallContext pre{};
            pre.push_u32(add_hash);
            inv_->invoke_guarded(nat::PRELOAD_MOD_ITEM_ASSET, pre);
            rage::NativeCallContext add{};
            add.push_handle(veh);
            add.push_u32(add_hash);
            inv_->invoke_guarded(nat::ADD_MOD_ITEM_TO_VEHICLE, add);
        }
        NVI_LOG_INFO("VehicleCustoms dyn_slot 0x%08X: remove=0x%08X add=0x%08X",
                     slot_hash, remove_hash, add_hash);
    });
}

void VehicleOptionsModule::max_out_performance() {
    engine_stage_ = 4;
    brakes_stage_ = 3;
    transmission_stage_ = 3;
    suspension_stage_ = 4;
    armor_stage_ = 5;
    turbo_enabled_ = true;
    nitro_installed_ = true;
    nitro_unlimited_ = true;
    nitro_capacity_ = 3.0f;
    bulletproof_tyres_ = true;
    dirty_tyres_ = true;
    power_mult_ = 1.60f;
    top_speed_pct_ = 40.0f;
    dirty_power_ = true;
    dirty_top_speed_ = true;

    if (fibers_ && !(online_ && online_->is_blocked())) {
        fibers_->spawn_job("veh_max_perf", [this]() {
            const auto veh = current_vehicle();
            if (!veh.valid()) return;
            rage::NativeCallContext mk{};
            mk.push_handle(veh);
            mk.push_i32(0);
            inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

            rage::NativeCallContext bp{};
            bp.push_handle(veh);
            bp.push_bool(true);
            inv_->invoke_guarded(nat::SET_VEHICLE_TYRE_BULLETPROOF, bp);

            rage::NativeCallContext nc{};
            nc.push_handle(veh);
            nc.push_f32(nitro_capacity_ * 100.0f);
            inv_->invoke_guarded(nat::OVERRIDE_NITROUS_CAP, nc);
            rage::NativeCallContext nl{};
            nl.push_handle(veh);
            nl.push_f32(1.0f);
            inv_->invoke_guarded(nat::SET_NITROUS_LEVEL, nl);
        });
    }
    if (ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), i18n::tr("vopt.customs.max_perf"), render::ToastSeverity::Success);
}

void VehicleOptionsModule::reset_all_mods_to_stock() {
    engine_stage_ = 0;
    brakes_stage_ = 0;
    transmission_stage_ = 0;
    suspension_stage_ = 0;
    armor_stage_ = 0;
    turbo_enabled_ = false;
    nitro_installed_ = false;
    nitro_unlimited_ = false;
    nitro_capacity_ = 1.0f;
    body_parts_.fill(0);
    window_tint_idx_ = 0;
    neon_enabled_ = false;
    xenon_mode_ = 0;
    horn_mode_ = 0;
    tyre_preset_ = 0;
    extras_.fill(false);
    power_mult_ = 1.0f;
    top_speed_pct_ = 0.0f;
    dirty_power_ = true;
    dirty_top_speed_ = true;
    for (auto& sl : discovered_slots_) {
        sl.selected_index = -1;
    }

    if (fibers_ && !(online_ && online_->is_blocked())) {
        fibers_->spawn_job("veh_reset_stock", [this]() {
            const auto veh = current_vehicle();
            if (!veh.valid()) return;
            for (const auto& sl : discovered_slots_) {
                for (uint32_t item : sl.item_hashes) {
                    rage::NativeCallContext rm{};
                    rm.push_handle(veh);
                    rm.push_u32(item);
                    inv_->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
                }
            }
            rage::NativeCallContext ns{};
            ns.push_handle(veh);
            ns.push_bool(true);
            inv_->invoke_guarded(nat::SUPPRESS_NEONS_ON_VEHICLE, ns);
        });
    }
    if (ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), i18n::tr("vopt.customs.reset_stock"), render::ToastSeverity::Info);
}

void VehicleOptionsModule::toggle_convertible_roof() {
    roof_lowered_ = !roof_lowered_;
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_conv_roof", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_bool(false);
        inv_->invoke_guarded(roof_lowered_ ? nat::LOWER_CONVERTIBLE_ROOF : nat::RAISE_CONVERTIBLE_ROOF, c);
    });
}

void VehicleOptionsModule::request_high_detail_model() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_hd_model", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext c{};
        c.push_handle(veh);
        inv_->invoke_guarded(nat::REQUEST_VEH_HIGH_DETAIL, c);
        if (ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), i18n::tr("vopt.customs.high_detail"), render::ToastSeverity::Info);
    });
}

void VehicleOptionsModule::apply_paint_to_vehicle(rage::EntityHandle veh) {
    if (!veh.valid() || !inv_) return;
    if (last_scanned_veh_.lo != veh.lo || discovered_slots_.empty()) {
        scan_vehicle_sync(veh, false);
    }

    rage::NativeCallContext mk{};
    mk.push_handle(veh);
    mk.push_i32(0);
    inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

    uint32_t model_hash = 0;
    {
        rage::NativeCallContext mc{};
        mc.push_handle(veh);
        if (inv_->invoke_guarded(nat::GET_ENTITY_MODEL, mc)) {
            model_hash = mc.result_u32();
        }
    }

    // Collect paint slots discovered via _GET_PURCHASABLE_PAINT_RGB
    std::vector<DiscoveredModSlot*> paint_slots;
    for (auto& sl : discovered_slots_) {
        if (sl.is_paint && !sl.paints.empty()) {
            paint_slots.push_back(&sl);
        }
    }
    if (paint_slots.empty()) {
        NVI_LOG_WARN("VehiclePaint: no paintable RAGE9 mod slots on vehicle (discovered=%zu)",
                     discovered_slots_.size());
        if (ui_) {
            ui_->push_toast(i18n::tr("vopt.customs.paint_sub"),
                            "No paint slot on this vehicle",
                            render::ToastSeverity::Warn);
        }
        return;
    }

    auto apply_nearest_to_slot = [&](DiscoveredModSlot* sl, int preset_idx) {
        if (!sl || sl->paints.empty()) return;
        const auto& target = kPaintPresets[static_cast<size_t>(std::clamp(preset_idx, 0, static_cast<int>(kPaintPresets.size()) - 1))];
        size_t best_i = 0;
        int64_t best_dist = INT64_MAX;
        for (size_t i = 0; i < sl->paints.size(); ++i) {
            const int64_t dr = static_cast<int64_t>(sl->paints[i].r) - target.r;
            const int64_t dg = static_cast<int64_t>(sl->paints[i].g) - target.g;
            const int64_t db = static_cast<int64_t>(sl->paints[i].b) - target.b;
            const int64_t d2 = dr * dr + dg * dg + db * db;
            if (d2 < best_dist) {
                best_dist = d2;
                best_i = i;
            }
        }
        const uint32_t new_item = sl->paints[best_i].item_hash;
        if (sl->selected_index >= 0 && static_cast<size_t>(sl->selected_index) < sl->item_hashes.size()) {
            const uint32_t old_item = sl->item_hashes[static_cast<size_t>(sl->selected_index)];
            if (old_item != 0 && old_item != new_item) {
                rage::NativeCallContext rm{};
                rm.push_handle(veh);
                rm.push_u32(old_item);
                inv_->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
            }
        }
        rage::NativeCallContext pre{};
        pre.push_u32(new_item);
        inv_->invoke_guarded(nat::PRELOAD_MOD_ITEM_ASSET, pre);

        rage::NativeCallContext add{};
        add.push_handle(veh);
        add.push_u32(new_item);
        inv_->invoke_guarded(nat::ADD_MOD_ITEM_TO_VEHICLE, add);

        for (size_t j = 0; j < sl->item_hashes.size(); ++j) {
            if (sl->item_hashes[j] == new_item) {
                sl->selected_index = static_cast<int>(j);
                break;
            }
        }
        NVI_LOG_INFO("VehiclePaint: slot=0x%08X applied item=0x%08X rgb=(%d,%d,%d) for '%s'",
                     sl->slot_hash, new_item, sl->paints[best_i].r, sl->paints[best_i].g, sl->paints[best_i].b, target.name);
    };

    apply_nearest_to_slot(paint_slots[0], primary_color_idx_);
    if (paint_slots.size() >= 2) {
        apply_nearest_to_slot(paint_slots[1], secondary_color_idx_);
    }
    if (paint_slots.size() >= 3) {
        apply_nearest_to_slot(paint_slots[2], pearlescent_idx_);
    }
}

void VehicleOptionsModule::apply_paint() {
    if (fibers_ && !(online_ && online_->is_blocked())) {
        fibers_->spawn_job("veh_apply_paint", [this]() {
            const auto veh = current_vehicle();
            if (!veh.valid()) return;
            apply_paint_to_vehicle(veh);
            if (ui_) {
                const auto& p = kPaintPresets[static_cast<size_t>(std::clamp(primary_color_idx_, 0, 15))];
                ui_->push_toast(i18n::tr("vopt.customs.paint_sub"), p.name, render::ToastSeverity::Success);
            }
        });
    }
}

void VehicleOptionsModule::restore_original_paint() {
    primary_color_idx_ = 0;
    primary_finish_idx_ = 0;
    secondary_color_idx_ = 0;
    pearlescent_idx_ = 0;
    if (fibers_ && !(online_ && online_->is_blocked())) {
        fibers_->spawn_job("veh_restore_paint", [this]() {
            const auto veh = current_vehicle();
            if (!veh.valid()) return;
            for (auto& sl : discovered_slots_) {
                if (!sl.is_paint) continue;
                if (sl.selected_index >= 0 && static_cast<size_t>(sl.selected_index) < sl.item_hashes.size()) {
                    const uint32_t cur_item = sl.item_hashes[static_cast<size_t>(sl.selected_index)];
                    if (cur_item != 0 && cur_item != sl.orig_item_hash) {
                        rage::NativeCallContext rm{};
                        rm.push_handle(veh);
                        rm.push_u32(cur_item);
                        inv_->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
                    }
                }
                if (sl.orig_item_hash != 0) {
                    rage::NativeCallContext pre{};
                    pre.push_u32(sl.orig_item_hash);
                    inv_->invoke_guarded(nat::PRELOAD_MOD_ITEM_ASSET, pre);
                    rage::NativeCallContext add{};
                    add.push_handle(veh);
                    add.push_u32(sl.orig_item_hash);
                    inv_->invoke_guarded(nat::ADD_MOD_ITEM_TO_VEHICLE, add);
                }
                sl.selected_index = -1;
                for (size_t j = 0; j < sl.item_hashes.size(); ++j) {
                    if (sl.item_hashes[j] == sl.orig_item_hash) {
                        sl.selected_index = static_cast<int>(j);
                        break;
                    }
                }
            }
            if (ui_) ui_->push_toast(i18n::tr("vopt.customs.paint_sub"), i18n::tr("vopt.customs.restore_paint"), render::ToastSeverity::Info);
        });
    }
}

void VehicleOptionsModule::refill_nitrous() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_refill_nitro", [this]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext nc{};
        nc.push_handle(veh);
        nc.push_f32(nitro_capacity_ * 100.0f);
        inv_->invoke_guarded(nat::OVERRIDE_NITROUS_CAP, nc);
        rage::NativeCallContext nl{};
        nl.push_handle(veh);
        nl.push_f32(1.0f);
        inv_->invoke_guarded(nat::SET_NITROUS_LEVEL, nl);
        if (ui_) ui_->push_toast(i18n::tr("vopt.customs.perf_sub"), i18n::tr("vopt.customs.nitro_refill"), render::ToastSeverity::Info);
    });
}

void VehicleOptionsModule::on_script_tick(double) {
    tele_.speedometer_on = speedometer_on_;
    tele_.use_mph = use_mph_;
    if (!inv_ || (online_ && online_->is_blocked())) {
        tele_.in_vehicle = false;
        tele_.speed_kmh = 0.0f;
        return;
    }
    const auto veh = current_vehicle();
    if (!veh.valid()) {
        tele_.in_vehicle = false;
        tele_.speed_kmh = 0.0f;
        return;
    }
    tele_.in_vehicle = true;

    // Live vehicle speed (m/s -> km/h)
    {
        rage::NativeCallContext sp{};
        sp.push_handle(veh);
        if (inv_->invoke_guarded(nat::GET_ENTITY_SPEED, sp)) {
            tele_.speed_kmh = sp.result_f32() * 3.6f;
        } else if (inv_->backend() == rage::InvokeBackend::MockPreview) {
            tele_.speed_kmh = cruise_active_ ? cruise_target_kmh_ : 68.0f;
        }
    }

    if (veh_god_mode_ || dirty_god_) {
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_bool(veh_god_mode_);
        inv_->invoke_guarded(nat::SET_ENTITY_INVINCIBLE, c);
        dirty_god_ = veh_god_mode_;
    }

    if (bulletproof_tyres_ || dirty_tyres_) {
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_bool(!bulletproof_tyres_);
        inv_->invoke_guarded(nat::SET_TYRES_CAN_BURST, c);
        dirty_tyres_ = bulletproof_tyres_;
    }

    if (infinite_fuel_nitro_ || nitro_unlimited_) {
        rage::NativeCallContext pf{};
        pf.push_handle(veh);
        pf.push_f32(1.0f);
        inv_->invoke_guarded(nat::SET_PETROL_FRACTION, pf);

        rage::NativeCallContext mf{};
        mf.push_handle(veh);
        mf.push_f32(0.25f);
        inv_->invoke_guarded(nat::SET_MIN_PETROL_FRACTION, mf);

        rage::NativeCallContext nc{};
        nc.push_handle(veh);
        nc.push_f32(nitro_capacity_ * 100.0f);
        inv_->invoke_guarded(nat::OVERRIDE_NITROUS_CAP, nc);

        rage::NativeCallContext nl{};
        nl.push_handle(veh);
        nl.push_f32(1.0f);
        inv_->invoke_guarded(nat::SET_NITROUS_LEVEL, nl);
    }

    if (auto_flip_) {
        rage::NativeCallContext rc{};
        rc.push_handle(veh);
        rc.push_i32(2);
        if (inv_->invoke_guarded(nat::GET_ENTITY_ROTATION, rc)) {
            const auto rot = rc.result_vec3_packed();
            const float roll_deg = std::fabs(rot.y) * 57.29578f;
            const float pitch_deg = std::fabs(rot.x) * 57.29578f;
            if (roll_deg > 78.0f || pitch_deg > 78.0f) {
                rage::NativeCallContext fl{};
                fl.push_handle(veh);
                fl.push_bool(true);
                fl.push_i32(0);
                fl.push_bool(false);
                inv_->invoke_guarded(nat::SET_VEH_ON_GROUND, fl);
            }
        }
    }

    if (horn_boost_ && input_) {
        const auto gp = input_->gamepad();
        const bool horn = input_->is_key_down('E') || ((gp.buttons & XINPUT_GAMEPAD_LEFT_THUMB) != 0);
        if (horn) {
            rage::NativeCallContext spd{};
            spd.push_handle(veh);
            spd.push_f32(horn_boost_speed_);
            spd.push_bool(true);
            inv_->invoke_guarded(nat::SET_VEHICLE_FWD_SPEED, spd);
        }
    }

    if (siren_active_ || dirty_siren_) {
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_bool(siren_active_);
        inv_->invoke_guarded(nat::SET_VEHICLE_SIREN, c);
        dirty_siren_ = siren_active_;
    }

    if (doors_locked_ || dirty_doors_) {
        rage::NativeCallContext c{};
        c.push_handle(veh);
        c.push_i32(doors_locked_ ? 2 : 1);
        inv_->invoke_guarded(nat::SET_VEHICLE_DOORS_LOCKED, c);
        dirty_doors_ = doors_locked_;
    }

    if (dirty_power_ || std::fabs(power_mult_ - 1.0f) > 0.01f) {
        rage::NativeCallContext p{};
        p.push_handle(veh);
        p.push_f32(power_mult_);
        inv_->invoke_guarded(nat::SET_VEH_CHEAT_POWER, p);
        dirty_power_ = std::fabs(power_mult_ - 1.0f) > 0.01f;
    }
    if (dirty_top_speed_ || top_speed_pct_ > 0.5f) {
        rage::NativeCallContext ts{};
        ts.push_handle(veh);
        ts.push_f32(top_speed_pct_);
        inv_->invoke_guarded(nat::MODIFY_VEH_TOP_SPEED, ts);
        dirty_top_speed_ = top_speed_pct_ > 0.5f;
    }
    if (dirty_deform_ || no_deformation_) {
        rage::NativeCallContext df{};
        df.push_handle(veh);
        df.push_bool(no_deformation_);
        inv_->invoke_guarded(nat::SET_VEH_DEFORM_DISABLED, df);
        dirty_deform_ = no_deformation_;
    }
    if (dirty_gravity_ || zero_gravity_) {
        rage::NativeCallContext gv{};
        gv.push_handle(veh);
        gv.push_bool(!zero_gravity_);
        inv_->invoke_guarded(nat::SET_VEHICLE_GRAVITY, gv);
        dirty_gravity_ = zero_gravity_;
    }
    if (dirty_strong_ || strong_chassis_) {
        for (uint64_t h : {nat::SET_VEHICLE_STRONG, nat::SET_VEH_STRONG_AXLES, nat::SET_VEH_UNBREAK_LIGHTS}) {
            rage::NativeCallContext sc{};
            sc.push_handle(veh);
            sc.push_bool(strong_chassis_);
            inv_->invoke_guarded(h, sc);
        }
        dirty_strong_ = strong_chassis_;
    }
    if (dirty_hazards_ || hazard_lights_) {
        for (int32_t side : {0, 1}) {
            rage::NativeCallContext hz{};
            hz.push_handle(veh);
            hz.push_i32(side);
            hz.push_bool(hazard_lights_);
            inv_->invoke_guarded(nat::SET_VEH_INDICATOR_LIGHTS, hz);
        }
        dirty_hazards_ = hazard_lights_;
    }
    if (dirty_mute_siren_ || mute_sirens_) {
        rage::NativeCallContext ms{};
        ms.push_handle(veh);
        ms.push_bool(mute_sirens_);
        inv_->invoke_guarded(nat::SET_VEH_MUTED_SIRENS, ms);
        dirty_mute_siren_ = mute_sirens_;
    }

    if (cruise_active_) {
        if (input_ && (input_->is_key_down('S') || input_->is_key_down(VK_SPACE))) {
            cruise_active_ = false;
            if (ui_) ui_->push_toast(i18n::tr("vopt.cruise"), "OFF (Brake)", render::ToastSeverity::Info);
        } else {
            const float target_mps = cruise_target_kmh_ / 3.6f;
            rage::NativeCallContext cr{};
            cr.push_handle(veh);
            cr.push_f32(target_mps);
            cr.push_bool(true);
            inv_->invoke_guarded(nat::SET_VEHICLE_FWD_SPEED, cr);
        }
    }
}

void VehicleOptionsModule::shutdown() {
    veh_god_mode_ = false;
    bulletproof_tyres_ = false;
    auto_flip_ = false;
    infinite_fuel_nitro_ = false;
    horn_boost_ = false;
    siren_active_ = false;
    doors_locked_ = false;
    power_mult_ = 1.0f;
    top_speed_pct_ = 0.0f;
    no_deformation_ = false;
    zero_gravity_ = false;
    strong_chassis_ = false;
    cruise_active_ = false;
    hazard_lights_ = false;
    mute_sirens_ = false;
    on_script_tick(0.0);
}

} // namespace nvi::modules
