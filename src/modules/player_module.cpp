// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/player_module.hpp"
#include "common/hash.hpp"
#include "common/logger.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace nvi::modules {

namespace {
// Binary-verified GTA VI 1.0.2.1 native hashes
namespace nat {
constexpr uint64_t PLAYER_PED_ID                    = 0x6471F11FF69D8A77ULL; // ->h
constexpr uint64_t DOES_ENTITY_EXIST                = 0xD1F0E9882BD42914ULL; // h->b
constexpr uint64_t GET_VEHICLE_PED_IS_USING         = 0xE5D157829F6B52FEULL; // h,b->h
constexpr uint64_t GET_ENTITY_COORDS                = 0x6C660BB25792A0F9ULL; // h,b->v3
constexpr uint64_t SET_ENTITY_COORDS_NO_OFFSET      = 0x53E25C7ADC65CCAEULL; // h,v3,b,b,b,f32->
constexpr uint64_t GET_ENTITY_HEADING               = 0x91D0AAF83DCF226AULL; // h->f32
constexpr uint64_t SET_ENTITY_HEADING               = 0xBA3B9AE430D463F9ULL; // h,f32->
constexpr uint64_t GET_ENTITY_HEALTH                = 0x158C3F087DC97878ULL; // h->i32
constexpr uint64_t GET_ENTITY_MAX_HEALTH            = 0x92E8F3C3EA28A89FULL; // h->i32
constexpr uint64_t SET_ENTITY_HEALTH                = 0x742054EA53D89812ULL; // h,i32,u64,u64,b,b->
constexpr uint64_t SET_ENTITY_INVINCIBLE            = 0x3BD903475A3C78C9ULL; // h,b->
constexpr uint64_t SET_PLAYER_INVINCIBLE            = 0x7FB384F8DD8F14DFULL; // h,b->
constexpr uint64_t SET_ENTITY_VISIBLE               = 0x37B27ED0E86B4B03ULL; // h,b,b->
constexpr uint64_t FREEZE_ENTITY_POSITION           = 0x294E68AB82610485ULL; // h,b->
constexpr uint64_t SET_ENTITY_COLLISION             = 0xF6BAC47309907DF6ULL; // h,b,b->
constexpr uint64_t CLEAR_PED_BLOOD_DAMAGE           = 0x5A5BA7E8701DD98AULL; // h->
constexpr uint64_t FORCE_SET_PED_ARMOUR_ZONE        = 0xD4074D363491668FULL; // h,f32,i32,b->
constexpr uint64_t GET_PED_TOTAL_ARMOUR             = 0x6FC6758E4241EB7CULL; // h->f32
constexpr uint64_t SET_PED_CAN_RAGDOLL              = 0xA95AB1D54ED7C88FULL; // h,b->
constexpr uint64_t SET_PED_CAN_RAGDOLL_IMPACT       = 0x16F545DA2066C11AULL; // h,b->
constexpr uint64_t GET_PLAYER_WANTED_LEVEL          = 0xF6740262543ACD06ULL; // h->i32
constexpr uint64_t SET_PLAYER_WANTED_LEVEL          = 0x88C97E5E37D82C5FULL; // h,i32->
constexpr uint64_t CLEAR_PLAYER_WANTED_LEVEL        = 0x6D738559B1B46693ULL; // h->
constexpr uint64_t SET_MAX_WANTED_LEVEL             = 0x11DC91E6D75B42D3ULL; // i32->
constexpr uint64_t SET_POLICE_IGNORE_PLAYER         = 0x3CDC5451252F7504ULL; // i32,b->
constexpr uint64_t SET_EVERYONE_IGNORE_PLAYER       = 0x76DA47ADCB9CF589ULL; // i32,b->
constexpr uint64_t REQUEST_MODEL                    = 0x9DB903CF05D701C5ULL; // u64->
constexpr uint64_t HAS_MODEL_LOADED                 = 0x622A2E49ED7C4747ULL; // u64->b
constexpr uint64_t SET_PLAYER_MODEL                 = 0x895CEAF912BFC7FFULL; // i32,u64->
constexpr uint64_t SET_MODEL_AS_NO_LONGER_NEEDED    = 0xD742B065B5269106ULL; // u64->
constexpr uint64_t SET_PED_CONFIG_FLAG              = 0x40BE3B9CE6EC01B3ULL; // h,i32,b->
constexpr uint64_t SET_PED_MOVE_RATE_OVERRIDE       = 0x5AF5C62EF7A407F0ULL; // h,f32->
constexpr uint64_t CHANGE_PED_STAMINA               = 0x3F1794613C2B48ABULL; // h,f32->b
constexpr uint64_t CLEAR_PED_ENV_DIRT               = 0x597BAD5A9A7A26AAULL; // h->
constexpr uint64_t CLEAR_PED_WETNESS                = 0x255BC181638DF889ULL; // h->
constexpr uint64_t GET_PLAYER_CHARACTER_HASH        = 0x6BB683FC651CCE47ULL; // i32->u32
constexpr uint64_t GET_PARTNER_PED                  = 0xDA47D31E9BE29968ULL; // ->h
constexpr uint64_t CHANGE_PLAYER_TO_PED             = 0x0AB768C90340657CULL; // i32,h,b,b,b->
constexpr uint64_t INV_GET_INVENTORY_ID             = 0x5C09919CEC2DCB5DULL; // h->i32
constexpr uint64_t INV_GET_CHARACTER_INVENTORY_ID   = 0x1D700EA3D8997483ULL; // i32->i32
constexpr uint64_t INV_GET_QUANTITY_IN_PATHSET      = 0xF130826A5222E183ULL; // i32,u32,u32->i64
constexpr uint64_t INV_ADD_ITEM_TO_PED              = 0xCB938A84ADA7AA53ULL; // h,i32,u64,i32->u64
constexpr uint64_t INV_APPLY_UPDATES                = 0x1CBAF3CD83359F0EULL; // ->
constexpr uint64_t INV_GET_CHARACTER_ROOT_GUID      = 0x3A4F8A203A40DC55ULL; // i32,u64->
constexpr uint64_t INV_GET_GUID_FROM_ITEMID         = 0xE7A37576779202C1ULL; // i32,u64,u32,u32,u64->b
constexpr uint64_t GET_PED_MONEY                    = 0x45784518C096EBA4ULL; // h->u32
constexpr uint64_t SET_PED_MONEY                    = 0x797B3E4A563769F1ULL; // h,i32->
constexpr uint64_t STAT_LOG_MONEY_EARNED            = 0x591D551A3AEFC4CCULL; // u32,u64->
} // namespace nat

constexpr uint32_t kCurrencyItemHash = 0x7C407083U;
constexpr uint32_t kWalletSlotHash   = 0xF8248DC6U;
constexpr uint32_t kWalletPathHash   = 0x96F2DE61U;
constexpr uint32_t kBankPathHash     = 0x545AA73AU;
constexpr uint32_t kStashPathHash    = 0xA1768710U;

struct CashPreset {
    int64_t amount;
    const char* label;
};
constexpr std::array<CashPreset, 5> kCashPresets{{
    {1000LL, "$1,000"},
    {10000LL, "$10,000"},
    {100000LL, "$100,000"},
    {1000000LL, "$1,000,000"},
    {10000000LL, "$10,000,000"}
}};

struct ModelPreset {
    const char* name;
    const char* label;
};
constexpr std::array<ModelPreset, 6> kModelPresets{{
    {"player_zero", "Lucia (player_zero)"},
    {"player_one", "Jason (player_one)"},
    {"a_m_y_skater_01", "Skater Male"},
    {"a_f_y_hipster_01", "Hipster Female"},
    {"a_c_alligator_01", "Leonida Alligator"},
    {"a_c_sharktiger", "Tiger Shark"}
}};
} // namespace

void PlayerModule::init(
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

    reg_->register_page({"player", "root", "menu.player"});
    reg_->register_page({"player_movement", "player", "player.movement_sub"});
    reg_->register_page({"player_models", "player", "player.models_sub"});
    reg_->register_page({"player_wallet", "player", "player.wallet_sub"});

    reg_->register_item({"player.movement_sub", "player", "player.movement_sub", "player.movement_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "player_movement"});
    reg_->register_item({"player.models_sub", "player", "player.models_sub", "player.models_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "player_models"});
    reg_->register_item({"player.wallet_sub", "player", "player.wallet_sub", "player.wallet_sub_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "player_wallet"});

    reg_->register_item({"player.god_mode", "player", "player.god_mode", "player.god_mode_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return god_mode_ ? 1.f : 0.f; },
        [this](float v) { god_mode_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.auto_heal", "player", "player.auto_heal", "player.auto_heal_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return auto_heal_ ? 1.f : 0.f; },
        [this](float v) { auto_heal_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.heal_now", "player", "player.heal_now", "player.heal_now_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) { trigger_quick_heal(); }, {}, ""});

    reg_->register_item({"player.max_armour", "player", "player.max_armour", "player.max_armour_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            if (!fibers_) return;
            fibers_->spawn_job("player_max_armour", [this]() {
                const auto ped = query_player_ped();
                if (!ped.valid()) return;
                for (int32_t z = 0; z < 6; ++z) {
                    rage::NativeCallContext ctx{};
                    ctx.push_handle(ped);
                    ctx.push_f32(100.0f);
                    ctx.push_i32(z);
                    ctx.push_bool(false);
                    inv_->invoke_guarded(nat::FORCE_SET_PED_ARMOUR_ZONE, ctx);
                }
            });
        }, {}, ""});

    reg_->register_item({"player.auto_armour", "player", "player.auto_armour", "player.auto_armour_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return auto_armour_ ? 1.f : 0.f; },
        [this](float v) { auto_armour_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.wanted_level", "player", "player.wanted_level", "player.wanted_level_desc",
        FeatureKind::IntSlider, FeatureFlag::None, 0.f, 6.f, 1.f, "%d",
        [this]() { return static_cast<float>(pending_wanted_ >= 0 ? pending_wanted_ : tele_.wanted_level); },
        [this](float v) { pending_wanted_ = std::clamp(static_cast<int32_t>(std::lround(v)), 0, 6); },
        {}, {}, ""});

    reg_->register_item({"player.never_wanted", "player", "player.never_wanted", "player.never_wanted_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return never_wanted_ ? 1.f : 0.f; },
        [this](float v) { never_wanted_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.clear_wanted", "player", "player.clear_wanted", "player.clear_wanted_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) { trigger_clear_wanted(); }, {}, ""});

    reg_->register_item({"player.police_ignore", "player", "player.police_ignore", "player.police_ignore_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return police_ignore_ ? 1.f : 0.f; },
        [this](float v) { police_ignore_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.everyone_ignore", "player", "player.everyone_ignore", "player.everyone_ignore_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return everyone_ignore_ ? 1.f : 0.f; },
        [this](float v) { everyone_ignore_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.noclip", "player", "player.noclip", "player.noclip_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return noclip_ ? 1.f : 0.f; },
        [this](float v) {
            const bool next = v > 0.5f;
            if (next != noclip_) toggle_noclip();
        }, {}, {}, ""});

    reg_->register_item({"player.noclip_speed", "player", "player.noclip_speed", "player.noclip_speed_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 5.f, 150.f, 5.f, "%.0f m/s",
        [this]() { return noclip_speed_; },
        [this](float v) { noclip_speed_ = std::clamp(v, 5.f, 150.f); }, {}, {}, ""});

    reg_->register_item({"player.no_ragdoll", "player", "player.no_ragdoll", "player.no_ragdoll_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return no_ragdoll_ ? 1.f : 0.f; },
        [this](float v) { no_ragdoll_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.invisible", "player", "player.invisible", "player.invisible_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return invisible_ ? 1.f : 0.f; },
        [this](float v) { invisible_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.freeze", "player", "player.freeze", "player.freeze_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return frozen_ ? 1.f : 0.f; },
        [this](float v) { frozen_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.model_preset", "player_models", "player.model_preset", "player.model_preset_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, static_cast<float>(kModelPresets.size() - 1), 1.f, "",
        [this]() { return static_cast<float>(model_idx_); },
        [this](float v) {
            const int n = static_cast<int>(kModelPresets.size());
            model_idx_ = ((static_cast<int>(std::lround(v)) % n) + n) % n;
        },
        {},
        [this]() { return std::string(kModelPresets[static_cast<size_t>(model_idx_)].label); },
        ""});

    reg_->register_item({"player.apply_model", "player_models", "player.apply_model", "player.apply_model_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {},
        [this](uint64_t) {
            request_model_swap_async(kModelPresets[static_cast<size_t>(model_idx_)].name);
        }, {}, ""});

    reg_->register_item({"player.swap_partner", "player_models", "player.swap_partner", "player.swap_partner_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {}, [this](uint64_t) {
            if (!fibers_ || (online_ && online_->is_blocked())) return;
            fibers_->spawn_job("player_swap_partner", [this]() {
                rage::NativeCallContext pp{};
                if (!inv_->invoke_guarded(nat::GET_PARTNER_PED, pp)) return;
                const auto partner = pp.result_handle();
                if (!partner.valid()) return;
                rage::NativeCallContext sw{};
                sw.push_i32(0);
                sw.push_handle(partner);
                sw.push_bool(true);
                sw.push_bool(false);
                sw.push_bool(false);
                inv_->invoke_guarded(nat::CHANGE_PLAYER_TO_PED, sw);
            });
        }, {}, ""});

    // Movement & Perks submenu
    reg_->register_item({"player.infinite_stamina", "player_movement", "player.infinite_stamina", "player.infinite_stamina_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return infinite_stamina_ ? 1.f : 0.f; },
        [this](float v) { infinite_stamina_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.seatbelt", "player_movement", "player.seatbelt", "player.seatbelt_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return seatbelt_ ? 1.f : 0.f; },
        [this](float v) { seatbelt_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.no_crit", "player_movement", "player.no_crit", "player.no_crit_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return no_crit_hits_ ? 1.f : 0.f; },
        [this](float v) { no_crit_hits_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.never_drown", "player_movement", "player.never_drown", "player.never_drown_desc",
        FeatureKind::Toggle, FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [this]() { return never_drown_ ? 1.f : 0.f; },
        [this](float v) { never_drown_ = v > 0.5f; }, {}, {}, ""});

    reg_->register_item({"player.run_speed", "player_movement", "player.run_speed", "player.run_speed_desc",
        FeatureKind::FloatSlider, FeatureFlag::Persistable, 1.0f, 2.5f, 0.1f, "%.1fx",
        [this]() { return run_speed_mult_; },
        [this](float v) { run_speed_mult_ = std::clamp(v, 1.0f, 2.5f); }, {}, {}, ""});

    // Wallet & Balances + Cash Injection
    auto fmt_cash = [](int64_t val) {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "$%lld", static_cast<long long>(val));
        return std::string(buf);
    };
    reg_->register_item({"player.wallet_cash", "player_wallet", "player.wallet_cash", "player.wallet_cash_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "",
        {}, {}, {}, [this, fmt_cash]() { return fmt_cash(cash_wallet_); }, ""});
    reg_->register_item({"player.bank_cash", "player_wallet", "player.bank_cash", "player.bank_cash_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "",
        {}, {}, {}, [this, fmt_cash]() { return fmt_cash(cash_bank_); }, ""});
    reg_->register_item({"player.stash_cash", "player_wallet", "player.stash_cash", "player.stash_cash_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "",
        {}, {}, {}, [this, fmt_cash]() { return fmt_cash(cash_stash_); }, ""});
    reg_->register_item({"player.pocket_cash", "player_wallet", "player.pocket_cash", "player.pocket_cash_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "",
        {}, {}, {}, [this, fmt_cash]() { return fmt_cash(cash_pocket_); }, ""});

    reg_->register_item({"player.cash_amount", "player_wallet", "player.cash_amount", "player.cash_amount_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, static_cast<float>(kCashPresets.size() - 1), 1.f, "",
        [this]() { return static_cast<float>(cash_preset_idx_); },
        [this](float v) {
            const int n = static_cast<int>(kCashPresets.size());
            cash_preset_idx_ = ((static_cast<int>(std::lround(v)) % n) + n) % n;
        },
        {},
        [this]() { return std::string(kCashPresets[static_cast<size_t>(cash_preset_idx_)].label); },
        ""});

    reg_->register_item({"player.add_wallet_cash", "player_wallet", "player.add_wallet_cash", "player.add_wallet_cash_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {},
        [this](uint64_t) {
            trigger_add_cash(kCashPresets[static_cast<size_t>(cash_preset_idx_)].amount, false);
        }, {}, ""});

    reg_->register_item({"player.add_pocket_cash", "player_wallet", "player.add_pocket_cash", "player.add_pocket_cash_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        {}, {},
        [this](uint64_t) {
            trigger_add_cash(kCashPresets[static_cast<size_t>(cash_preset_idx_)].amount, true);
        }, {}, ""});
}

int32_t PlayerModule::query_inventory_id(rage::EntityHandle ped) noexcept {
    if (!inv_ || !ped.valid()) return 0;
    rage::NativeCallContext iv{};
    iv.push_handle(ped);
    if (inv_->invoke_guarded(nat::INV_GET_INVENTORY_ID, iv)) {
        const int32_t inv_id = iv.result_i32();
        if (inv_id != 0 && inv_id != -1) return inv_id;
    }
    rage::NativeCallContext ch{};
    ch.push_i32(0);
    if (inv_->invoke_guarded(nat::INV_GET_CHARACTER_INVENTORY_ID, ch)) {
        return ch.result_i32();
    }
    return 0;
}

int64_t PlayerModule::read_currency_balance(int32_t inv_id, uint32_t path_hash) noexcept {
    if (!inv_ || inv_id == 0 || inv_id == -1) return 0;
    rage::NativeCallContext q{};
    q.push_i32(inv_id);
    q.push_u32(kCurrencyItemHash);
    q.push_u32(path_hash);
    return inv_->invoke_guarded(nat::INV_GET_QUANTITY_IN_PATHSET, q)
        ? static_cast<int64_t>(q.result_u64()) : 0;
}

void PlayerModule::trigger_add_cash(int64_t amount, bool pocket_only) {
    if (!fibers_ || !inv_ || amount <= 0 || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("player_add_cash", [this, amount, pocket_only]() {
        const auto ped = query_player_ped();
        if (!ped.valid()) return;

        if (pocket_only) {
            rage::NativeCallContext gm{};
            gm.push_handle(ped);
            const int64_t cur = inv_->invoke_guarded(nat::GET_PED_MONEY, gm)
                ? static_cast<int64_t>(gm.result_u32()) : 0;
            const int32_t next_val = static_cast<int32_t>(std::clamp<int64_t>(cur + amount, 0, 65000));
            rage::NativeCallContext sm{};
            sm.push_handle(ped);
            sm.push_i32(next_val);
            inv_->invoke_guarded(nat::SET_PED_MONEY, sm);
            cash_pocket_ = next_val;
            if (ui_) {
                char msg[96]{};
                std::snprintf(msg, sizeof(msg), "Ped pocket set to $%d", next_val);
                ui_->push_toast("Wallet", msg, render::ToastSeverity::Success);
            }
            return;
        }

        const int32_t inv_id = query_inventory_id(ped);
        const int64_t before_wallet = read_currency_balance(inv_id, kWalletPathHash);

        alignas(16) uint64_t root_guid[8]{};
        if (inv_id != 0 && inv_id != -1) {
            rage::NativeCallContext rg{};
            rg.push_i32(inv_id);
            rg.push_u64(reinterpret_cast<uint64_t>(root_guid));
            inv_->invoke_guarded(nat::INV_GET_CHARACTER_ROOT_GUID, rg);
        }

        alignas(16) uint64_t item_guid[8]{};
        bool found_existing_guid = false;
        if (inv_id != 0 && inv_id != -1) {
            rage::NativeCallContext gg{};
            gg.push_i32(inv_id);
            gg.push_u64(reinterpret_cast<uint64_t>(root_guid));
            gg.push_u32(kCurrencyItemHash);
            gg.push_u32(kWalletSlotHash);
            gg.push_u64(reinterpret_cast<uint64_t>(item_guid));
            found_existing_guid = inv_->invoke_guarded(nat::INV_GET_GUID_FROM_ITEMID, gg) && gg.result_bool();
        }

        const int32_t clamped_amt = static_cast<int32_t>(std::clamp<int64_t>(amount, 1, 20000000));
        alignas(16) uint64_t out_guid[16]{};
        if (found_existing_guid) {
            std::memcpy(out_guid, item_guid, sizeof(item_guid));
        }

        rage::NativeCallContext add_ctx{};
        add_ctx.push_handle(ped);
        add_ctx.push_u32(kCurrencyItemHash);
        add_ctx.push_u64(reinterpret_cast<uint64_t>(out_guid));
        add_ctx.push_i32(clamped_amt);
        const bool add_ok = inv_->invoke_guarded(nat::INV_ADD_ITEM_TO_PED, add_ctx);
        const uint64_t add_ret = add_ok ? add_ctx.result_u64() : 0ULL;

        {
            rage::NativeCallContext upd{};
            inv_->invoke_guarded(nat::INV_APPLY_UPDATES, upd);
        }

        fibers_->yield_ms(60);
        int64_t after_wallet = read_currency_balance(inv_id, kWalletPathHash);

        // Retry once passing root_guid in case empty-wallet expects parent node GUID
        if (after_wallet <= before_wallet && root_guid[0] != 0) {
            alignas(16) uint64_t retry_guid[16]{};
            std::memcpy(retry_guid, root_guid, sizeof(root_guid));
            rage::NativeCallContext r2{};
            r2.push_handle(ped);
            r2.push_u32(kCurrencyItemHash);
            r2.push_u64(reinterpret_cast<uint64_t>(retry_guid));
            r2.push_i32(clamped_amt);
            inv_->invoke_guarded(nat::INV_ADD_ITEM_TO_PED, r2);
            rage::NativeCallContext upd{};
            inv_->invoke_guarded(nat::INV_APPLY_UPDATES, upd);
            fibers_->yield_ms(60);
            after_wallet = read_currency_balance(inv_id, kWalletPathHash);
        }

        cash_wallet_ = after_wallet;
        NVI_LOG_INFO("PlayerModule::add_cash inv_id=0x%X existing_guid=%d add_ok=%d ret=0x%llX before=%lld after=%lld",
                     inv_id, found_existing_guid ? 1 : 0, add_ok ? 1 : 0,
                     static_cast<unsigned long long>(add_ret),
                     static_cast<long long>(before_wallet),
                     static_cast<long long>(after_wallet));

        if (after_wallet > before_wallet) {
            if (ui_) {
                char msg[96]{};
                std::snprintf(msg, sizeof(msg), "Wallet +$%lld (now $%lld)",
                              static_cast<long long>(after_wallet - before_wallet),
                              static_cast<long long>(after_wallet));
                ui_->push_toast("Wallet", msg, render::ToastSeverity::Success);
            }
        } else {
            // Also bump ped pocket money (16-bit fallback) and notify honestly
            rage::NativeCallContext gm{};
            gm.push_handle(ped);
            const int64_t cur_pocket = inv_->invoke_guarded(nat::GET_PED_MONEY, gm)
                ? static_cast<int64_t>(gm.result_u32()) : 0;
            const int32_t next_pocket = static_cast<int32_t>(std::clamp<int64_t>(cur_pocket + amount, 0, 65000));
            rage::NativeCallContext sm{};
            sm.push_handle(ped);
            sm.push_i32(next_pocket);
            inv_->invoke_guarded(nat::SET_PED_MONEY, sm);
            cash_pocket_ = next_pocket;
            if (ui_) {
                char msg[112]{};
                std::snprintf(msg, sizeof(msg), "Inventory blocked ($%lld unchanged); pocket=$%d (see nativevi.log)",
                              static_cast<long long>(after_wallet), next_pocket);
                ui_->push_toast("Wallet", msg, render::ToastSeverity::Warn);
            }
        }
    });
}

rage::EntityHandle PlayerModule::query_player_ped() noexcept {
    if (!inv_) return {};
    rage::NativeCallContext ctx{};
    if (!inv_->invoke_guarded(nat::PLAYER_PED_ID, ctx)) return {};
    return ctx.result_handle();
}

rage::EntityHandle PlayerModule::query_current_vehicle(rage::EntityHandle ped) noexcept {
    if (!inv_ || !ped.valid()) return {};
    rage::NativeCallContext ctx{};
    ctx.push_handle(ped);
    ctx.push_bool(false);
    if (!inv_->invoke_guarded(nat::GET_VEHICLE_PED_IS_USING, ctx)) return {};
    const auto veh = ctx.result_handle();
    if (!veh.valid()) return {};
    rage::NativeCallContext ex{};
    ex.push_handle(veh);
    if (!inv_->invoke_guarded(nat::DOES_ENTITY_EXIST, ex) || !ex.result_bool()) return {};
    return veh;
}

void PlayerModule::trigger_quick_heal() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("player_heal", [this]() {
        const auto ped = query_player_ped();
        if (!ped.valid()) return;
        int32_t max_hp = 200;
        {
            rage::NativeCallContext mx{};
            mx.push_handle(ped);
            if (inv_->invoke_guarded(nat::GET_ENTITY_MAX_HEALTH, mx) && mx.result_i32() > 0) {
                max_hp = mx.result_i32();
            }
        }
        rage::NativeCallContext sh{};
        sh.push_handle(ped);
        sh.push_i32(max_hp);
        sh.push_u64(0);
        sh.push_u64(0);
        sh.push_bool(false);
        sh.push_bool(false);
        inv_->invoke_guarded(nat::SET_ENTITY_HEALTH, sh);

        rage::NativeCallContext bl{};
        bl.push_handle(ped);
        inv_->invoke_guarded(nat::CLEAR_PED_BLOOD_DAMAGE, bl);
    });
}

void PlayerModule::trigger_clear_wanted() {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    pending_wanted_ = 0;
    fibers_->spawn_job("player_clear_wanted", [this]() {
        const auto ped = query_player_ped();
        if (!ped.valid()) return;
        rage::NativeCallContext ctx{};
        ctx.push_handle(ped);
        inv_->invoke_guarded(nat::CLEAR_PLAYER_WANTED_LEVEL, ctx);
    });
}

void PlayerModule::toggle_noclip() {
    noclip_ = !noclip_;
    noclip_has_pos_ = false;
    tele_.noclip_active = noclip_;
}

void PlayerModule::apply_noclip(double dt, rage::EntityHandle ped) {
    auto target = query_current_vehicle(ped);
    if (!target.valid()) target = ped;
    if (!target.valid()) return;

    if (!noclip_has_pos_) {
        rage::NativeCallContext c{};
        c.push_handle(target);
        c.push_bool(true);
        if (inv_->invoke_guarded(nat::GET_ENTITY_COORDS, c)) {
            noclip_pos_ = c.result_vec3_packed();
            noclip_has_pos_ = true;
        }
    }

    float heading_rad = tele_.heading_rad;
    {
        rage::NativeCallContext hctx{};
        hctx.push_handle(target);
        if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, hctx)) {
            heading_rad = hctx.result_f32();
        }
    }

    // Freeze + disable collision while noclipping
    {
        rage::NativeCallContext f{};
        f.push_handle(target);
        f.push_bool(true);
        inv_->invoke_guarded(nat::FREEZE_ENTITY_POSITION, f);
    }
    {
        rage::NativeCallContext col{};
        col.push_handle(target);
        col.push_bool(false);
        col.push_bool(false);
        inv_->invoke_guarded(nat::SET_ENTITY_COLLISION, col);
    }
    dirty_noclip_ = true;

    float fwd = 0.0f, right = 0.0f, up = 0.0f, yaw_delta = 0.0f;
    float mult = 1.0f;
    if (input_) {
        if (input_->is_key_down('W')) fwd += 1.0f;
        if (input_->is_key_down('S')) fwd -= 1.0f;
        if (input_->is_key_down('D')) right += 1.0f;
        if (input_->is_key_down('A')) right -= 1.0f;
        if (input_->is_key_down(VK_SPACE) || input_->is_key_down('E')) up += 1.0f;
        if (input_->is_key_down('C') || input_->is_key_down('Q')) up -= 1.0f;
        if (input_->is_key_down(VK_SHIFT)) mult = 3.0f;
        else if (input_->is_key_down(VK_CONTROL)) mult = 0.25f;

        const auto gp = input_->gamepad();
        if (gp.connected) {
            fwd += gp.ly;
            right += gp.lx;
            up += (gp.rt - gp.lt);
            yaw_delta -= gp.rx * 2.2f * static_cast<float>(dt);
        }
    }

    heading_rad += yaw_delta;
    const float fx = -std::sin(heading_rad);
    const float fy = std::cos(heading_rad);
    const float rx = std::cos(heading_rad);
    const float ry = std::sin(heading_rad);
    const float step = noclip_speed_ * mult * static_cast<float>(std::clamp(dt, 0.001, 0.1));

    noclip_pos_.x += (fx * fwd + rx * right) * step;
    noclip_pos_.y += (fy * fwd + ry * right) * step;
    noclip_pos_.z += up * step;

    rage::NativeCallContext sc{};
    sc.push_handle(target);
    sc.push_vec3_packed(noclip_pos_);
    sc.push_bool(false);
    sc.push_bool(false);
    sc.push_bool(false);
    sc.push_f32(0.0f);
    inv_->invoke_guarded(nat::SET_ENTITY_COORDS_NO_OFFSET, sc);

    if (yaw_delta != 0.0f) {
        rage::NativeCallContext sh{};
        sh.push_handle(target);
        sh.push_f32(heading_rad);
        inv_->invoke_guarded(nat::SET_ENTITY_HEADING, sh);
    }
    tele_.coords = noclip_pos_;
}

void PlayerModule::request_model_swap_async(std::string model_name) {
    if (!fibers_ || (online_ && online_->is_blocked())) return;
    fibers_->spawn_job("player_model_swap", [this, model_name = std::move(model_name)]() {
        const uint64_t hash = hash::murmur3_model64(model_name);
        {
            rage::NativeCallContext req{};
            req.push_u64(hash);
            if (!inv_->invoke_guarded(nat::REQUEST_MODEL, req)) return;
        }
        const uint64_t deadline = GetTickCount64() + 3000ULL;
        bool loaded = false;
        while (GetTickCount64() < deadline) {
            rage::NativeCallContext chk{};
            chk.push_u64(hash);
            if (inv_->invoke_guarded(nat::HAS_MODEL_LOADED, chk) && chk.result_bool()) {
                loaded = true;
                break;
            }
            fibers_->yield_ms(10);
        }
        if (!loaded) {
            NVI_LOG_WARN("PlayerModule: model '%s' timed out while streaming", model_name.c_str());
            return;
        }
        {
            rage::NativeCallContext sp{};
            sp.push_i32(0);
            sp.push_u64(hash);
            inv_->invoke_guarded(nat::SET_PLAYER_MODEL, sp);
        }
        {
            rage::NativeCallContext rel{};
            rel.push_u64(hash);
            inv_->invoke_guarded(nat::SET_MODEL_AS_NO_LONGER_NEEDED, rel);
        }
    });
}

void PlayerModule::on_script_tick(double dt_seconds) {
    if (!inv_) return;
    if (online_ && online_->is_blocked()) return;

    const auto ped = query_player_ped();
    if (!ped.valid()) return;

    // Telemetry queries
    {
        rage::NativeCallContext c{};
        c.push_handle(ped);
        c.push_bool(true);
        if (inv_->invoke_guarded(nat::GET_ENTITY_COORDS, c)) tele_.coords = c.result_vec3_packed();
    }
    {
        rage::NativeCallContext h{};
        h.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_ENTITY_HEADING, h)) tele_.heading_rad = h.result_f32();
    }
    {
        rage::NativeCallContext hp{};
        hp.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_ENTITY_HEALTH, hp)) tele_.health = hp.result_i32();
    }
    {
        rage::NativeCallContext mx{};
        mx.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_ENTITY_MAX_HEALTH, mx)) tele_.max_health = mx.result_i32();
    }
    {
        rage::NativeCallContext ar{};
        ar.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_PED_TOTAL_ARMOUR, ar)) tele_.total_armour = ar.result_f32();
    }
    {
        rage::NativeCallContext wl{};
        wl.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_PLAYER_WANTED_LEVEL, wl)) tele_.wanted_level = wl.result_i32();
    }

    // Apply or cleanly restore toggles
    if (god_mode_ || dirty_god_) {
        rage::NativeCallContext g1{};
        g1.push_handle(ped);
        g1.push_bool(god_mode_);
        inv_->invoke_guarded(nat::SET_ENTITY_INVINCIBLE, g1);

        rage::NativeCallContext g2{};
        g2.push_handle(ped);
        g2.push_bool(god_mode_);
        inv_->invoke_guarded(nat::SET_PLAYER_INVINCIBLE, g2);
        dirty_god_ = god_mode_;
    }

    if (auto_heal_ && tele_.max_health > 0 && tele_.health < tele_.max_health) {
        rage::NativeCallContext sh{};
        sh.push_handle(ped);
        sh.push_i32(tele_.max_health);
        sh.push_u64(0);
        sh.push_u64(0);
        sh.push_bool(false);
        sh.push_bool(false);
        inv_->invoke_guarded(nat::SET_ENTITY_HEALTH, sh);
    }

    if (auto_armour_ && tele_.total_armour < 599.0f) {
        for (int32_t z = 0; z < 6; ++z) {
            rage::NativeCallContext ar{};
            ar.push_handle(ped);
            ar.push_f32(100.0f);
            ar.push_i32(z);
            ar.push_bool(false);
            inv_->invoke_guarded(nat::FORCE_SET_PED_ARMOUR_ZONE, ar);
        }
    }

    if (pending_wanted_ >= 0) {
        rage::NativeCallContext sw{};
        sw.push_handle(ped);
        sw.push_i32(pending_wanted_);
        inv_->invoke_guarded(nat::SET_PLAYER_WANTED_LEVEL, sw);
        pending_wanted_ = -1;
    }

    if (never_wanted_ || dirty_never_wanted_) {
        rage::NativeCallContext mw{};
        mw.push_i32(never_wanted_ ? 0 : 6);
        inv_->invoke_guarded(nat::SET_MAX_WANTED_LEVEL, mw);
        if (never_wanted_ && tele_.wanted_level > 0) {
            rage::NativeCallContext cw{};
            cw.push_handle(ped);
            inv_->invoke_guarded(nat::CLEAR_PLAYER_WANTED_LEVEL, cw);
        }
        dirty_never_wanted_ = never_wanted_;
    }

    if (police_ignore_ || dirty_police_ignore_) {
        rage::NativeCallContext pi{};
        pi.push_handle(ped);
        pi.push_bool(police_ignore_);
        inv_->invoke_guarded(nat::SET_POLICE_IGNORE_PLAYER, pi);
        dirty_police_ignore_ = police_ignore_;
    }

    if (everyone_ignore_ || dirty_everyone_ignore_) {
        rage::NativeCallContext ei{};
        ei.push_handle(ped);
        ei.push_bool(everyone_ignore_);
        inv_->invoke_guarded(nat::SET_EVERYONE_IGNORE_PLAYER, ei);
        dirty_everyone_ignore_ = everyone_ignore_;
    }

    auto set_cfg_flag = [&](int32_t flag, bool val) {
        rage::NativeCallContext cf{};
        cf.push_handle(ped);
        cf.push_i32(flag);
        cf.push_bool(val);
        inv_->invoke_guarded(nat::SET_PED_CONFIG_FLAG, cf);
    };

    if (infinite_stamina_ || dirty_stamina_) {
        set_cfg_flag(540, infinite_stamina_);
        if (infinite_stamina_) {
            rage::NativeCallContext st{};
            st.push_handle(ped);
            st.push_f32(100.0f);
            inv_->invoke_guarded(nat::CHANGE_PED_STAMINA, st);
        }
        dirty_stamina_ = infinite_stamina_;
    }

    if (seatbelt_ || dirty_seatbelt_) {
        set_cfg_flag(6, seatbelt_);
        dirty_seatbelt_ = seatbelt_;
    }

    if (no_crit_hits_ || dirty_crit_) {
        set_cfg_flag(209, no_crit_hits_);
        dirty_crit_ = no_crit_hits_;
    }

    if (never_drown_ || dirty_drown_) {
        set_cfg_flag(211, !never_drown_);
        dirty_drown_ = never_drown_;
    }

    if (std::fabs(run_speed_mult_ - 1.0f) > 0.01f || dirty_run_speed_) {
        rage::NativeCallContext mr{};
        mr.push_handle(ped);
        mr.push_f32(run_speed_mult_);
        inv_->invoke_guarded(nat::SET_PED_MOVE_RATE_OVERRIDE, mr);
        dirty_run_speed_ = std::fabs(run_speed_mult_ - 1.0f) > 0.01f;
    }

    // Refresh currency balances gently
    {
        const int32_t inv_id = query_inventory_id(ped);
        if (inv_id != 0 && inv_id != -1) {
            cash_wallet_ = read_currency_balance(inv_id, kWalletPathHash);
            cash_bank_ = read_currency_balance(inv_id, kBankPathHash);
            cash_stash_ = read_currency_balance(inv_id, kStashPathHash);
        }
        rage::NativeCallContext gm{};
        gm.push_handle(ped);
        if (inv_->invoke_guarded(nat::GET_PED_MONEY, gm)) {
            cash_pocket_ = static_cast<int32_t>(gm.result_u32());
        }
    }

    if (no_ragdoll_ || dirty_no_ragdoll_) {
        const bool allow_ragdoll = !no_ragdoll_;
        rage::NativeCallContext r1{};
        r1.push_handle(ped);
        r1.push_bool(allow_ragdoll);
        inv_->invoke_guarded(nat::SET_PED_CAN_RAGDOLL, r1);

        rage::NativeCallContext r2{};
        r2.push_handle(ped);
        r2.push_bool(allow_ragdoll);
        inv_->invoke_guarded(nat::SET_PED_CAN_RAGDOLL_IMPACT, r2);
        dirty_no_ragdoll_ = no_ragdoll_;
    }

    if (invisible_ || dirty_invisible_) {
        rage::NativeCallContext vis{};
        vis.push_handle(ped);
        vis.push_bool(!invisible_);
        vis.push_bool(false);
        inv_->invoke_guarded(nat::SET_ENTITY_VISIBLE, vis);
        dirty_invisible_ = invisible_;
    }

    if (noclip_) {
        apply_noclip(dt_seconds, ped);
    } else if (dirty_noclip_) {
        auto target = query_current_vehicle(ped);
        if (!target.valid()) target = ped;
        rage::NativeCallContext f{};
        f.push_handle(target);
        f.push_bool(frozen_);
        inv_->invoke_guarded(nat::FREEZE_ENTITY_POSITION, f);
        rage::NativeCallContext col{};
        col.push_handle(target);
        col.push_bool(true);
        col.push_bool(true);
        inv_->invoke_guarded(nat::SET_ENTITY_COLLISION, col);
        dirty_noclip_ = false;
    } else if (frozen_ || dirty_frozen_) {
        rage::NativeCallContext f{};
        f.push_handle(ped);
        f.push_bool(frozen_);
        inv_->invoke_guarded(nat::FREEZE_ENTITY_POSITION, f);
        dirty_frozen_ = frozen_;
    }

    tele_.noclip_active = noclip_;
}

void PlayerModule::shutdown() {
    if (!inv_ || (online_ && online_->is_blocked())) return;
    const auto ped = query_player_ped();
    if (!ped.valid()) return;

    if (dirty_god_) {
        rage::NativeCallContext g{};
        g.push_handle(ped);
        g.push_bool(false);
        inv_->invoke_guarded(nat::SET_ENTITY_INVINCIBLE, g);
    }
    if (dirty_never_wanted_) {
        rage::NativeCallContext mw{};
        mw.push_i32(6);
        inv_->invoke_guarded(nat::SET_MAX_WANTED_LEVEL, mw);
    }
    if (dirty_invisible_) {
        rage::NativeCallContext vis{};
        vis.push_handle(ped);
        vis.push_bool(true);
        vis.push_bool(false);
        inv_->invoke_guarded(nat::SET_ENTITY_VISIBLE, vis);
    }
    if (dirty_noclip_ || dirty_frozen_) {
        rage::NativeCallContext f{};
        f.push_handle(ped);
        f.push_bool(false);
        inv_->invoke_guarded(nat::FREEZE_ENTITY_POSITION, f);
        rage::NativeCallContext col{};
        col.push_handle(ped);
        col.push_bool(true);
        col.push_bool(true);
        inv_->invoke_guarded(nat::SET_ENTITY_COLLISION, col);
    }
}

} // namespace nvi::modules
