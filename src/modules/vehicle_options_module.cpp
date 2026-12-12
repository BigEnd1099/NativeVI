#include "modules/vehicle_options_module.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include "common/logger.hpp"
#include <Xinput.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace nvi::modules {

namespace {
namespace nat {
constexpr uint64_t PLAYER_PED_ID            = 0x6471F11FF69D8A77ULL;
constexpr uint64_t DOES_ENTITY_EXIST        = 0xD1F0E9882BD42914ULL;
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
constexpr uint64_t SET_VEHICLE_MOD_KIT           = 0x3A33F4F946FA55EEULL;
constexpr uint64_t GET_MOD_SLOTS_FOR_VEHICLE     = 0x2E5604C482904422ULL;
constexpr uint64_t GET_MOD_ITEMS_FOR_SLOT        = 0x0E0FD900737C79F8ULL;
constexpr uint64_t GET_CURRENT_MOD_ITEM_IN_SLOT  = 0x5F92584040AFFA8BULL;
constexpr uint64_t PRELOAD_MOD_ITEM_ASSET        = 0x813BB26FB97959B2ULL;
constexpr uint64_t ADD_MOD_ITEM_TO_VEHICLE       = 0xF8D9720AB9633C40ULL;
constexpr uint64_t REMOVE_MOD_ITEM_FROM_VEHICLE  = 0xBAF45734DD937C4EULL;
constexpr uint64_t GET_PURCHASABLE_PAINT_RGB     = 0xCC9674C536710C5CULL;
constexpr uint64_t GET_VEHICLE_COLOURS           = 0x9CD285459F2C40F9ULL;
constexpr uint64_t SET_TYRE_PRESET               = 0x26C8AB6462ED073BULL;
constexpr uint64_t SET_VEHICLE_TYRE_BULLETPROOF  = 0x066BB7701A1F08A3ULL;
constexpr uint64_t SET_VEHICLE_WHEELS_CAN_BREAK  = 0xFD8A04887C6EC83BULL;
constexpr uint64_t SUPPRESS_NEONS_ON_VEHICLE     = 0x2D3301DFFC5A2B99ULL;
constexpr uint64_t RESET_VEHICLE_PLATE_TEXT      = 0x627BE048D91DF1C7ULL;
constexpr uint64_t IS_VEHICLE_EXTRA_TURNED_ON    = 0xDAE82BAE3137EEBDULL;
constexpr uint64_t LOWER_CONVERTIBLE_ROOF        = 0x2B04D92D74EB602DULL;
constexpr uint64_t RAISE_CONVERTIBLE_ROOF        = 0x7B979FB614C5499EULL;
constexpr uint64_t GET_CONVERTIBLE_ROOF_STATE    = 0xB0FD0B996326BA85ULL;
constexpr uint64_t REQUEST_VEH_HIGH_DETAIL       = 0x742DDCA87B47E108ULL;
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

    // 1) Performance Mods
    reg_->register_item({"vopt.customs.engine", "vopt_customs_perf", "vopt.customs.engine", "vopt.customs.engine_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 4.f, 1.f, "",
        [this]() { return static_cast<float>(engine_stage_); },
        [this](float v) {
            engine_stage_ = wrap_idx(v, static_cast<int>(kEngineLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_ENGINE"), engine_stage_);
        },
        {}, [this]() { return std::string(kEngineLabels[static_cast<size_t>(engine_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.brakes", "vopt_customs_perf", "vopt.customs.brakes", "vopt.customs.brakes_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 3.f, 1.f, "",
        [this]() { return static_cast<float>(brakes_stage_); },
        [this](float v) {
            brakes_stage_ = wrap_idx(v, static_cast<int>(kTier4Labels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_BRAKES"), brakes_stage_);
        },
        {}, [this]() { return std::string(kTier4Labels[static_cast<size_t>(brakes_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.transmission", "vopt_customs_perf", "vopt.customs.transmission", "vopt.customs.transmission_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 3.f, 1.f, "",
        [this]() { return static_cast<float>(transmission_stage_); },
        [this](float v) {
            transmission_stage_ = wrap_idx(v, static_cast<int>(kTier4Labels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_TRANSMISSION"), transmission_stage_);
        },
        {}, [this]() { return std::string(kTier4Labels[static_cast<size_t>(transmission_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.suspension", "vopt_customs_perf", "vopt.customs.suspension", "vopt.customs.suspension_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 4.f, 1.f, "",
        [this]() { return static_cast<float>(suspension_stage_); },
        [this](float v) {
            suspension_stage_ = wrap_idx(v, static_cast<int>(kSuspLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_SUSPENSION"), suspension_stage_);
        },
        {}, [this]() { return std::string(kSuspLabels[static_cast<size_t>(suspension_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.armor", "vopt_customs_perf", "vopt.customs.armor", "vopt.customs.armor_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 5.f, 1.f, "",
        [this]() { return static_cast<float>(armor_stage_); },
        [this](float v) {
            armor_stage_ = wrap_idx(v, static_cast<int>(kArmorLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_ARMOR"), armor_stage_);
        },
        {}, [this]() { return std::string(kArmorLabels[static_cast<size_t>(armor_stage_)]); }, ""});

    reg_->register_item({"vopt.customs.turbo", "vopt_customs_perf", "vopt.customs.turbo", "vopt.customs.turbo_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return turbo_enabled_ ? 1.f : 0.f; },
        [this](float v) {
            turbo_enabled_ = v > 0.5f;
            apply_mod_slot_or_perf(hash::joaat32("MOD_TURBO"), turbo_enabled_ ? 1 : 0);
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.nitro_install", "vopt_customs_perf", "vopt.customs.nitro_install", "vopt.customs.nitro_install_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return nitro_installed_ ? 1.f : 0.f; },
        [this](float v) {
            nitro_installed_ = v > 0.5f;
            apply_mod_slot_or_perf(hash::joaat32("MOD_NITROUS"), nitro_installed_ ? 1 : 0);
            if (nitro_installed_) refill_nitrous();
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.nitro_unlimited", "vopt_customs_perf", "vopt.customs.nitro_unlimited", "vopt.customs.nitro_unlimited_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return nitro_unlimited_ ? 1.f : 0.f; },
        [this](float v) {
            nitro_unlimited_ = v > 0.5f;
            if (nitro_unlimited_ && !nitro_installed_) {
                nitro_installed_ = true;
                apply_mod_slot_or_perf(hash::joaat32("MOD_NITROUS"), 1);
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

    // 2) Aero & Bodywork (11 individual part selectors)
    for (size_t i = 0; i < kBodySlots.size(); ++i) {
        const auto& bs = kBodySlots[i];
        reg_->register_item({bs.id, "vopt_customs_body", bs.key, "vopt.customs.body_part_desc",
            FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 12.f, 1.f, "",
            [this, i]() { return static_cast<float>(body_parts_[i]); },
            [this, i, slot = hash::joaat32(bs.slot_name)](float v) {
                body_parts_[i] = wrap_idx(v, 13);
                apply_mod_slot_or_perf(slot, body_parts_[i]);
            },
            {},
            [this, i]() { return part_label(body_parts_[i]); },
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
                c.push_bool(bulletproof_tyres_);
                inv_->invoke_guarded(nat::SET_VEHICLE_TYRE_BULLETPROOF, c);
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
            apply_mod_slot_or_perf(hash::joaat32("MOD_WINDOW_TINT"), window_tint_idx_);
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
            });
            apply_mod_slot_or_perf(hash::joaat32("MOD_NEON"), neon_enabled_ ? (neon_color_idx_ + 1) : 0);
        }, {}, {}, ""});

    reg_->register_item({"vopt.customs.neon_color", "vopt_customs_wheels", "vopt.customs.neon_color", "vopt.customs.neon_color_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 7.f, 1.f, "",
        [this]() { return static_cast<float>(neon_color_idx_); },
        [this](float v) {
            neon_color_idx_ = wrap_idx(v, static_cast<int>(kNeonLabels.size()));
            if (neon_enabled_) apply_mod_slot_or_perf(hash::joaat32("MOD_NEON"), neon_color_idx_ + 1);
        },
        {}, [this]() { return std::string(kNeonLabels[static_cast<size_t>(neon_color_idx_)]); }, ""});

    reg_->register_item({"vopt.customs.xenon", "vopt_customs_wheels", "vopt.customs.xenon", "vopt.customs.xenon_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 5.f, 1.f, "",
        [this]() { return static_cast<float>(xenon_mode_); },
        [this](float v) {
            xenon_mode_ = wrap_idx(v, static_cast<int>(kXenonLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_XENON"), xenon_mode_);
        },
        {}, [this]() { return std::string(kXenonLabels[static_cast<size_t>(xenon_mode_)]); }, ""});

    reg_->register_item({"vopt.customs.horn", "vopt_customs_wheels", "vopt.customs.horn", "vopt.customs.horn_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 5.f, 1.f, "",
        [this]() { return static_cast<float>(horn_mode_); },
        [this](float v) {
            horn_mode_ = wrap_idx(v, static_cast<int>(kHornLabels.size()));
            apply_mod_slot_or_perf(hash::joaat32("MOD_HORNS"), horn_mode_);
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
                apply_mod_slot_or_perf(hash::joaat32(("MOD_EXTRA_" + std::to_string(i + 1)).c_str()), extras_[i] ? 1 : 0);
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

void VehicleOptionsModule::apply_mod_slot_or_perf(uint32_t logical_slot, int level_idx) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("veh_apply_mod", [this, logical_slot, level_idx]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
        rage::NativeCallContext mk{};
        mk.push_handle(veh);
        mk.push_i32(0);
        inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

        // Apply discovered RAGE9 slot item if matched, else apply synthetic mod item or performance mapping
        for (auto& sl : discovered_slots_) {
            if (sl.slot_hash == logical_slot && !sl.item_hashes.empty()) {
                if (level_idx <= 0) {
                    const int prev = sl.selected_index;
                    sl.selected_index = -1;
                    if (prev >= 0 && static_cast<size_t>(prev) < sl.item_hashes.size()) {
                        rage::NativeCallContext rm{};
                        rm.push_handle(veh);
                        rm.push_u32(sl.item_hashes[static_cast<size_t>(prev)]);
                        inv_->invoke_guarded(nat::REMOVE_MOD_ITEM_FROM_VEHICLE, rm);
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
                return;
            }
        }

        // Also update cheat power / top speed scalars when tuning engine or transmission in case native slot is N/A on build
        if (logical_slot == hash::joaat32("MOD_ENGINE")) {
            power_mult_ = std::max(power_mult_, 1.0f + static_cast<float>(level_idx) * 0.15f);
            dirty_power_ = true;
        } else if (logical_slot == hash::joaat32("MOD_TRANSMISSION")) {
            top_speed_pct_ = std::max(top_speed_pct_, static_cast<float>(level_idx) * 10.0f);
            dirty_top_speed_ = true;
        }
    });
}

void VehicleOptionsModule::scan_current_vehicle_slots() {
    auto run_scan = [this]() {
        discovered_slots_.clear();
        const auto veh = current_vehicle();
        if (!veh.valid() && (!inv_ || inv_->backend() != rage::InvokeBackend::MockPreview)) {
            if (ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), "No active vehicle", render::ToastSeverity::Warn);
            return;
        }
        last_scanned_veh_ = veh;

        if (inv_ && inv_->backend() == rage::InvokeBackend::MockPreview) {
            struct MockSlotDef { const char* name; uint32_t hash; int items; };
            constexpr MockSlotDef kMockSlots[] = {
                {"Engine",        0x11000001u, 4},
                {"Brakes",        0x11000002u, 3},
                {"Transmission",  0x11000003u, 3},
                {"Suspension",    0x11000004u, 4},
                {"Spoiler",       0x11000005u, 6},
                {"Front Bumper",  0x11000006u, 5},
                {"Rear Bumper",   0x11000007u, 5},
                {"Exhaust",       0x11000008u, 4},
                {"Primary Paint", 0x11000009u, 16},
            };
            for (const auto& ms : kMockSlots) {
                DiscoveredModSlot sl;
                sl.slot_hash = ms.hash;
                sl.label = ms.name;
                for (int k = 1; k <= ms.items; ++k) {
                    sl.item_hashes.push_back(ms.hash + static_cast<uint32_t>(k * 100));
                }
                discovered_slots_.push_back(std::move(sl));
            }
            if (ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), "Scanned " + std::to_string(discovered_slots_.size()) + " slots", render::ToastSeverity::Success);
            return;
        }

        if (!veh.valid() || !inv_) return;
        rage::NativeCallContext mk{};
        mk.push_handle(veh);
        mk.push_i32(0);
        inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

        // RAGE9 script array buffer [count, cap, items...] (64-bit aligned)
        uint64_t slots_buf[66]{};
        slots_buf[0] = 64;
        rage::NativeCallContext sc{};
        sc.push_handle(veh);
        sc.push_u64(reinterpret_cast<uint64_t>(slots_buf));
        if (inv_->invoke_guarded(nat::GET_MOD_SLOTS_FOR_VEHICLE, sc)) {
            const uint32_t count = static_cast<uint32_t>(std::min<uint64_t>(slots_buf[1], 64));
            for (uint32_t i = 0; i < count; ++i) {
                const uint32_t slot_hash = static_cast<uint32_t>(slots_buf[2 + i] & 0xFFFFFFFFULL);
                if (slot_hash == 0) continue;
                DiscoveredModSlot sl;
                sl.slot_hash = slot_hash;
                char lbl[32]{};
                std::snprintf(lbl, sizeof(lbl), "Slot 0x%08X", slot_hash);
                sl.label = lbl;

                uint64_t items_buf[66]{};
                items_buf[0] = 64;
                rage::NativeCallContext ic{};
                ic.push_handle(veh);
                ic.push_u32(slot_hash);
                ic.push_u64(reinterpret_cast<uint64_t>(items_buf));
                ic.push_u64(0);
                if (inv_->invoke_guarded(nat::GET_MOD_ITEMS_FOR_SLOT, ic)) {
                    const uint32_t icnt = static_cast<uint32_t>(std::min<uint64_t>(items_buf[1], 64));
                    for (uint32_t j = 0; j < icnt; ++j) {
                        sl.item_hashes.push_back(static_cast<uint32_t>(items_buf[2 + j] & 0xFFFFFFFFULL));
                    }
                }
                if (!sl.item_hashes.empty()) {
                    rage::NativeCallContext cur{};
                    cur.push_handle(veh);
                    cur.push_u32(slot_hash);
                    if (inv_->invoke_guarded(nat::GET_CURRENT_MOD_ITEM_IN_SLOT, cur)) {
                        const uint32_t cur_item = cur.result_u32();
                        for (size_t j = 0; j < sl.item_hashes.size(); ++j) {
                            if (sl.item_hashes[j] == cur_item) {
                                sl.selected_index = static_cast<int>(j);
                                break;
                            }
                        }
                    }
                    discovered_slots_.push_back(std::move(sl));
                }
            }
        }
        if (ui_) ui_->push_toast(i18n::tr("vopt.customs_sub"), "Scanned " + std::to_string(discovered_slots_.size()) + " slots", render::ToastSeverity::Info);
    };

    if (fibers_) {
        fibers_->spawn_job("veh_scan_slots", std::move(run_scan));
    } else {
        run_scan();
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
    const uint32_t remove_hash = (prev >= 0 && prev < n) ? sl.item_hashes[static_cast<size_t>(prev)] : 0u;
    const uint32_t add_hash = (sl.selected_index >= 0 && sl.selected_index < n) ? sl.item_hashes[static_cast<size_t>(sl.selected_index)] : 0u;
    fibers_->spawn_job("veh_dyn_mod", [this, remove_hash, add_hash]() {
        const auto veh = current_vehicle();
        if (!veh.valid()) return;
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
    if (!orig_paint_captured_) {
        int32_t p1 = 0, p2 = 0;
        rage::NativeCallContext gc{};
        gc.push_handle(veh);
        gc.push_u64(reinterpret_cast<uint64_t>(&p1));
        gc.push_u64(reinterpret_cast<uint64_t>(&p2));
        if (inv_->invoke_guarded(nat::GET_VEHICLE_COLOURS, gc)) {
            orig_primary_color_ = p1;
            orig_secondary_color_ = p2;
            orig_paint_captured_ = true;
        }
    }
    // Query matching paint item via RAGE9 paint RGB lookup + apply mod kit
    rage::NativeCallContext mk{};
    mk.push_handle(veh);
    mk.push_i32(0);
    inv_->invoke_guarded(nat::SET_VEHICLE_MOD_KIT, mk);

    const auto& p = kPaintPresets[static_cast<size_t>(std::clamp(primary_color_idx_, 0, 15))];
    const uint32_t paint_tag = hash::joaat32(p.name) ^ static_cast<uint32_t>(primary_finish_idx_ * 31);
    rage::NativeCallContext rgb{};
    rgb.push_u32(paint_tag);
    inv_->invoke_guarded(nat::GET_PURCHASABLE_PAINT_RGB, rgb);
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
            apply_paint_to_vehicle(veh);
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
