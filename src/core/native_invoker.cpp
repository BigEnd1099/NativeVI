// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "core/native_invoker.hpp"
#include "core/seh_boundary.hpp"
#include "common/hash.hpp"
#include "common/logger.hpp"
#include <algorithm>
#include <cmath>

namespace nvi::rage {

namespace {
// Binary-compatible RAGE9 scrNativeCallContext layout (matches ScriptHookVI/VISE)
struct alignas(16) ScrNativeCallContext {
    void* return_value;
    uint32_t arg_count;
    uint32_t _pad0;
    void* args;
    uint32_t data_count;
    uint32_t _pad1;
    uint64_t vector_space[24];
};

struct RawHandlerTrampolineCtx {
    NativeHandlerFn fn;
    ScrNativeCallContext* scr_ctx;
};

void invoke_raw_handler_trampoline(void* p) {
    auto* c = static_cast<RawHandlerTrampolineCtx*>(p);
    c->fn(c->scr_ctx);
}

struct ViceHookTrampolineCtx {
    const NviViceHookTable* vh;
    uint64_t hash;
    NativeCallContext* ctx;
    uint64_t* out_ret;
};

void invoke_vicehook_trampoline(void* p) {
    auto* c = static_cast<ViceHookTrampolineCtx*>(p);
    c->vh->nativeInit(c->hash);
    for (uint32_t i = 0; i < c->ctx->arg_cell_count; ++i) {
        c->vh->nativePush64(c->ctx->arg_cells[i]);
    }
    c->out_ret = c->vh->nativeCall();
}

struct ViceHookSpawnVehPedCtx {
    int (*fn)(uint64_t, const float*, float, uint64_t*);
    uint64_t hash;
    float pos[3];
    float heading;
    uint64_t out_h[2];
    int ok;
};

void invoke_vh_spawn_veh_ped(void* p) {
    auto* c = static_cast<ViceHookSpawnVehPedCtx*>(p);
    c->ok = c->fn(c->hash, c->pos, c->heading, c->out_h);
}

struct ViceHookSpawnObjCtx {
    int (*fn)(uint64_t, const float*, uint64_t*);
    uint64_t hash;
    float pos[3];
    uint64_t out_h[2];
    int ok;
};

void invoke_vh_spawn_obj(void* p) {
    auto* c = static_cast<ViceHookSpawnObjCtx*>(p);
    c->ok = c->fn(c->hash, c->pos, c->out_h);
}
} // namespace

void NativeInvoker::configure(InvokeBackend backend, uintptr_t game_base, const NviHostBridgeV1* bridge) {
    std::lock_guard lock(mu_);
    backend_ = backend;
    game_base_ = game_base;
    if (bridge) {
        vicehook_ = bridge->vicehook;
        vise_ = bridge->vise;
    } else {
        vicehook_ = {};
        vise_ = {};
    }
    // Always deny known debug-crash natives
    denylist_.insert(0xE9E059751754C3C4ULL); // VI_CRASH_NOW_INT
    denylist_.insert(0x3B9F0298A695E807ULL); // VI_CRASH_NOW_STRING
}

void NativeInvoker::set_fault_callback(FaultToastFn cb) {
    std::lock_guard lock(mu_);
    fault_cb_ = std::move(cb);
}

void NativeInvoker::add_deny_hash(uint64_t hash) {
    std::lock_guard lock(mu_);
    denylist_.insert(hash);
}

void NativeInvoker::register_rva_handler(uint64_t hash, uint32_t rva) {
    if (!game_base_ || !rva) return;
    std::lock_guard lock(mu_);
    handlers_[hash] = reinterpret_cast<NativeHandlerFn>(game_base_ + rva);
}

void NativeInvoker::register_direct_handler(uint64_t hash, NativeHandlerFn fn) {
    if (!fn) return;
    std::lock_guard lock(mu_);
    handlers_[hash] = fn;
}

bool NativeInvoker::has_native(uint64_t hash) const {
    if (is_denylisted(hash) || is_quarantined(hash)) return false;
    if (backend_ == InvokeBackend::MockPreview) return true;
    if (backend_ == InvokeBackend::ViceHook && vicehook_.nativeExists) {
        return vicehook_.nativeExists(hash) != 0;
    }
    std::lock_guard lock(mu_);
    return handlers_.find(hash) != handlers_.end();
}

bool NativeInvoker::is_denylisted(uint64_t hash) const {
    std::lock_guard lock(mu_);
    return denylist_.find(hash) != denylist_.end();
}

bool NativeInvoker::is_quarantined(uint64_t hash) const {
    std::lock_guard lock(mu_);
    return quarantine_.find(hash) != quarantine_.end();
}

std::vector<QuarantineEntry> NativeInvoker::quarantined_entries() const {
    std::lock_guard lock(mu_);
    std::vector<QuarantineEntry> out;
    out.reserve(quarantine_.size());
    for (const auto& [_, e] : quarantine_) out.push_back(e);
    return out;
}

void NativeInvoker::clear_quarantine() {
    std::lock_guard lock(mu_);
    quarantine_.clear();
}

bool NativeInvoker::invoke_guarded(uint64_t hash, NativeCallContext& ctx) noexcept {
    if (ctx.overflowed || ctx.arg_cell_count > NativeCallContext::kMaxArgCells) {
        NVI_LOG_ERROR("NativeInvoker: argument cell overflow blocked for 0x%016llX",
                      static_cast<unsigned long long>(hash));
        return false;
    }

    InvokeBackend active_backend = InvokeBackend::None;
    NativeHandlerFn direct_fn = nullptr;
    NviViceHookTable vh_copy{};
    NviViseBridgeTable vise_copy{};
    FaultToastFn toast_cb;

    {
        std::lock_guard lock(mu_);
        if (denylist_.find(hash) != denylist_.end()) {
            return false;
        }
        if (quarantine_.find(hash) != quarantine_.end()) {
            return false;
        }
        active_backend = backend_;
        if (auto it = handlers_.find(hash); it != handlers_.end()) {
            direct_fn = it->second;
        }
        vh_copy = vicehook_;
        vise_copy = vise_;
        toast_cb = fault_cb_;
    }

    if (active_backend == InvokeBackend::MockPreview && !direct_fn) {
        return invoke_mock(hash, ctx);
    }

    auto record_fault = [&](const core::SehFaultInfo& fault) {
        {
            std::lock_guard lock(mu_);
            quarantine_.emplace(hash, QuarantineEntry{hash, fault.fault_code, fault.fault_address});
        }
        NVI_LOG_ERROR("SEH QUARANTINE: native 0x%016llX faulted (code=0x%08X at 0x%llX)",
                      static_cast<unsigned long long>(hash),
                      fault.fault_code,
                      static_cast<unsigned long long>(fault.fault_address));
        if (toast_cb) {
            toast_cb(hash, fault.fault_code);
        }
    };

    if (direct_fn) {
        ScrNativeCallContext scr{};
        scr.return_value = ctx.return_cells;
        scr.arg_count = ctx.arg_cell_count;
        scr.args = ctx.arg_cells;

        RawHandlerTrampolineCtx tramp{direct_fn, &scr};
        core::SehFaultInfo fault{};
        if (!core::seh_invoke_raw(&invoke_raw_handler_trampoline, &tramp, &fault)) {
            record_fault(fault);
            return false;
        }
        return true;
    }

    if (active_backend == InvokeBackend::ViceHook && vh_copy.nativeInit && vh_copy.nativePush64 && vh_copy.nativeCall) {
        if (vh_copy.nativeExists && vh_copy.nativeExists(hash) == 0) {
            return false;
        }
        ViceHookTrampolineCtx tramp{&vh_copy, hash, &ctx, nullptr};
        core::SehFaultInfo fault{};
        if (!core::seh_invoke_raw(&invoke_vicehook_trampoline, &tramp, &fault)) {
            record_fault(fault);
            return false;
        }
        if (tramp.out_ret) {
            ctx.return_cells[0] = tramp.out_ret[0];
            ctx.return_cells[1] = tramp.out_ret[1];
        }
        return true;
    }

    if (active_backend == InvokeBackend::ViseAbi11 && vise_copy.invoke_native) {
        const int32_t rc = vise_copy.invoke_native(
            hash, ctx.arg_cells, ctx.arg_cell_count, ctx.return_cells, NativeCallContext::kMaxRetCells);
        return rc == 0;
    }

    return false;
}

bool NativeInvoker::spawn_vehicle(uint64_t model_hash, Vec3 pos, float heading_rad, EntityHandle& out_handle) noexcept {
    out_handle = {};
    InvokeBackend active_backend = InvokeBackend::None;
    NviViceHookTable vh_copy{};
    {
        std::lock_guard lock(mu_);
        active_backend = backend_;
        vh_copy = vicehook_;
        if (active_backend == InvokeBackend::MockPreview) {
            ++mock_.spawned_vehicle_count;
            mock_.last_spawned_vehicle = model_hash;
            mock_.current_vehicle = EntityHandle{0x20000000ULL + mock_.spawned_vehicle_count, 1ULL};
            mock_.veh_owned_by_player = false;
            mock_.veh_stolen = true;
            mock_.veh_has_tracker = true;
            out_handle = mock_.current_vehicle;
            return true;
        }
    }
    if (active_backend == InvokeBackend::ViceHook && vh_copy.spawnVehicle) {
        ViceHookSpawnVehPedCtx c{vh_copy.spawnVehicle, model_hash, {pos.x, pos.y, pos.z}, heading_rad, {0, 0}, 0};
        core::SehFaultInfo fault{};
        if (!core::seh_invoke_raw(&invoke_vh_spawn_veh_ped, &c, &fault) || c.ok == 0) {
            return false;
        }
        out_handle = EntityHandle{c.out_h[0], c.out_h[1]};
        return out_handle.valid();
    }
    return false;
}

bool NativeInvoker::spawn_ped(uint64_t model_hash, Vec3 pos, float heading_rad, EntityHandle& out_handle) noexcept {
    out_handle = {};
    InvokeBackend active_backend = InvokeBackend::None;
    NviViceHookTable vh_copy{};
    {
        std::lock_guard lock(mu_);
        active_backend = backend_;
        vh_copy = vicehook_;
        if (active_backend == InvokeBackend::MockPreview) {
            ++mock_.spawned_ped_count;
            mock_.last_spawned_ped = model_hash;
            out_handle = EntityHandle{0x30000000ULL + mock_.spawned_ped_count, 1ULL};
            return true;
        }
    }
    if (active_backend == InvokeBackend::ViceHook && vh_copy.spawnPed) {
        ViceHookSpawnVehPedCtx c{vh_copy.spawnPed, model_hash, {pos.x, pos.y, pos.z}, heading_rad, {0, 0}, 0};
        core::SehFaultInfo fault{};
        if (!core::seh_invoke_raw(&invoke_vh_spawn_veh_ped, &c, &fault) || c.ok == 0) {
            return false;
        }
        out_handle = EntityHandle{c.out_h[0], c.out_h[1]};
        return out_handle.valid();
    }
    return false;
}

bool NativeInvoker::spawn_object(uint64_t model_hash, Vec3 pos, EntityHandle& out_handle) noexcept {
    out_handle = {};
    InvokeBackend active_backend = InvokeBackend::None;
    NviViceHookTable vh_copy{};
    {
        std::lock_guard lock(mu_);
        active_backend = backend_;
        vh_copy = vicehook_;
        if (active_backend == InvokeBackend::MockPreview) {
            ++mock_.spawned_object_count;
            mock_.last_spawned_object = model_hash;
            out_handle = EntityHandle{0x40000000ULL + mock_.spawned_object_count, 1ULL};
            return true;
        }
    }
    if (active_backend == InvokeBackend::ViceHook && vh_copy.spawnObject) {
        ViceHookSpawnObjCtx c{vh_copy.spawnObject, model_hash, {pos.x, pos.y, pos.z}, {0, 0}, 0};
        core::SehFaultInfo fault{};
        if (!core::seh_invoke_raw(&invoke_vh_spawn_obj, &c, &fault) || c.ok == 0) {
            return false;
        }
        out_handle = EntityHandle{c.out_h[0], c.out_h[1]};
        return out_handle.valid();
    }
    return false;
}

void NativeInvoker::tick_mock_simulation(double dt_seconds) noexcept {
    std::lock_guard lock(mu_);
    if (backend_ != InvokeBackend::MockPreview || mock_.clock_paused) return;
    mock_clock_accum_ += dt_seconds * static_cast<double>(mock_.time_scale) * 30.0;
    while (mock_clock_accum_ >= 1.0) {
        mock_clock_accum_ -= 1.0;
        if (++mock_.clock_second >= 60) {
            mock_.clock_second = 0;
            if (++mock_.clock_minute >= 60) {
                mock_.clock_minute = 0;
                mock_.clock_hour = (mock_.clock_hour + 1) % 24;
            }
        }
    }
}

bool NativeInvoker::invoke_mock(uint64_t hash, NativeCallContext& ctx) noexcept {
    std::lock_guard lock(mu_);
    auto as_f32 = [](uint64_t cell) {
        uint32_t bits = static_cast<uint32_t>(cell & 0xFFFFFFFFULL);
        float f = 0.f;
        std::memcpy(&f, &bits, 4);
        return f;
    };
    auto set_f32 = [&](float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, 4);
        ctx.return_cells[0] = bits;
    };
    auto set_vec3_packed = [&](Vec3 v) {
        uint32_t xb = 0, yb = 0, zb = 0;
        std::memcpy(&xb, &v.x, 4);
        std::memcpy(&yb, &v.y, 4);
        std::memcpy(&zb, &v.z, 4);
        ctx.return_cells[0] = static_cast<uint64_t>(xb) | (static_cast<uint64_t>(yb) << 32);
        ctx.return_cells[1] = static_cast<uint64_t>(zb);
    };
    auto get_vec3_packed = [&](uint32_t start_cell) -> Vec3 {
        const uint64_t c0 = ctx.arg_cells[start_cell];
        const uint64_t c1 = ctx.arg_cells[start_cell + 1];
        Vec3 v{};
        uint32_t xb = static_cast<uint32_t>(c0 & 0xFFFFFFFFULL);
        uint32_t yb = static_cast<uint32_t>(c0 >> 32);
        uint32_t zb = static_cast<uint32_t>(c1 & 0xFFFFFFFFULL);
        std::memcpy(&v.x, &xb, 4);
        std::memcpy(&v.y, &yb, 4);
        std::memcpy(&v.z, &zb, 4);
        return v;
    };

    switch (hash) {
        // PLAYER
        case 0x6471F11FF69D8A77ULL: // PLAYER_PED_ID
            ctx.return_cells[0] = mock_.player_ped.lo;
            ctx.return_cells[1] = mock_.player_ped.hi;
            return true;
        case 0xD1F0E9882BD42914ULL: // DOES_ENTITY_EXIST
            ctx.return_cells[0] = (ctx.arg_cells[0] == mock_.player_ped.lo ||
                                   (mock_.current_vehicle.valid() && ctx.arg_cells[0] == mock_.current_vehicle.lo))
                                      ? 1ULL
                                      : 0ULL;
            return true;
        case 0x6C660BB25792A0F9ULL: // GET_ENTITY_COORDS
            set_vec3_packed(mock_.coords);
            return true;
        case 0x53E25C7ADC65CCAEULL: // SET_ENTITY_COORDS_NO_OFFSET
            if (ctx.arg_cell_count >= 4) {
                mock_.coords = get_vec3_packed(2);
            }
            return true;
        case 0x91D0AAF83DCF226AULL: // GET_ENTITY_HEADING
            set_f32(mock_.heading_rad);
            return true;
        case 0xBA3B9AE430D463F9ULL: // SET_ENTITY_HEADING
            if (ctx.arg_cell_count >= 3) mock_.heading_rad = as_f32(ctx.arg_cells[2]);
            return true;
        case 0x158C3F087DC97878ULL: // GET_ENTITY_HEALTH
            ctx.return_cells[0] = static_cast<uint64_t>(mock_.health);
            return true;
        case 0x92E8F3C3EA28A89FULL: // GET_ENTITY_MAX_HEALTH
            ctx.return_cells[0] = static_cast<uint64_t>(mock_.max_health);
            return true;
        case 0x742054EA53D89812ULL: // SET_ENTITY_HEALTH
            if (ctx.arg_cell_count >= 3) mock_.health = static_cast<int32_t>(ctx.arg_cells[2]);
            return true;
        case 0x3BD903475A3C78C9ULL: // SET_ENTITY_INVINCIBLE
        case 0x7FB384F8DD8F14DFULL: // SET_PLAYER_INVINCIBLE
            if (ctx.arg_cell_count >= 3) mock_.invincible = (ctx.arg_cells[2] != 0);
            return true;
        case 0x37B27ED0E86B4B03ULL: // SET_ENTITY_VISIBLE
            if (ctx.arg_cell_count >= 3) mock_.visible = (ctx.arg_cells[2] != 0);
            return true;
        case 0x294E68AB82610485ULL: // FREEZE_ENTITY_POSITION
            if (ctx.arg_cell_count >= 3) mock_.frozen = (ctx.arg_cells[2] != 0);
            return true;
        case 0xF6BAC47309907DF6ULL: // SET_ENTITY_COLLISION
            if (ctx.arg_cell_count >= 3) mock_.collision = (ctx.arg_cells[2] != 0);
            return true;
        case 0xA95AB1D54ED7C88FULL: // SET_PED_CAN_RAGDOLL
            if (ctx.arg_cell_count >= 3) mock_.can_ragdoll = (ctx.arg_cells[2] != 0);
            return true;
        case 0x16F545DA2066C11AULL: // SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT
        case 0x5A5BA7E8701DD98AULL: // CLEAR_PED_BLOOD_DAMAGE
            return true;
        case 0xD4074D363491668FULL: // _FORCE_SET_PED_ARMOUR_ON_BODY_PART
            if (ctx.arg_cell_count >= 4) {
                const float val = as_f32(ctx.arg_cells[2]);
                const int32_t zone = static_cast<int32_t>(ctx.arg_cells[3]);
                if (zone >= 0 && zone < 6) mock_.armour_zones[zone] = val;
            }
            return true;
        case 0x6FC6758E4241EB7CULL: { // _GET_PED_TOTAL_ARMOUR
            float total = 0.f;
            for (float a : mock_.armour_zones) total += a;
            set_f32(total);
            return true;
        }
        case 0xF6740262543ACD06ULL: // GET_PLAYER_WANTED_LEVEL
            ctx.return_cells[0] = static_cast<uint64_t>(mock_.wanted_level);
            return true;
        case 0x88C97E5E37D82C5FULL: // SET_PLAYER_WANTED_LEVEL
            if (ctx.arg_cell_count >= 3) {
                mock_.wanted_level = std::clamp(static_cast<int32_t>(ctx.arg_cells[2]), 0, mock_.max_wanted_level);
            }
            return true;
        case 0x6D738559B1B46693ULL: // CLEAR_PLAYER_WANTED_LEVEL
            mock_.wanted_level = 0;
            return true;
        case 0x11DC91E6D75B42D3ULL: // SET_MAX_WANTED_LEVEL
            if (ctx.arg_cell_count >= 1) {
                mock_.max_wanted_level = std::clamp(static_cast<int32_t>(ctx.arg_cells[0]), 0, 6);
                mock_.wanted_level = std::min(mock_.wanted_level, mock_.max_wanted_level);
            }
            return true;
        case 0x3CDC5451252F7504ULL: // SET_POLICE_IGNORE_PLAYER
            if (ctx.arg_cell_count >= 2) mock_.police_ignore = (ctx.arg_cells[1] != 0);
            return true;
        case 0x76DA47ADCB9CF589ULL: // SET_EVERYONE_IGNORE_PLAYER
            if (ctx.arg_cell_count >= 2) mock_.everyone_ignore = (ctx.arg_cells[1] != 0);
            return true;
        case 0xE5D157829F6B52FEULL: // GET_VEHICLE_PED_IS_USING
        case 0xA05403BD9B8C2E0DULL: // GET_VEHICLE_PED_IS_IN fallback
            ctx.return_cells[0] = mock_.current_vehicle.lo;
            ctx.return_cells[1] = mock_.current_vehicle.hi;
            return true;
        case 0x3954A11BDFD4E440ULL: // MAP::IS_WAYPOINT_ACTIVE
            ctx.return_cells[0] = mock_.waypoint_active ? 1ULL : 0ULL;
            return true;
        case 0x3C0878C4D64CF2F8ULL: // MAP::_GET_WAYPOINT_COORDS
            set_vec3_packed(mock_.waypoint_coords);
            return true;
        case 0x12754704D63DB404ULL: // PATH::GET_APPROX_HEIGHT_FOR_POINT
            set_f32(31.5f);
            return true;
        case 0x46B2A15AF2D22DCFULL: // PATH::_FIND_CLOSEST_NAVMESH_POINT
            set_vec3_packed(Vec3{mock_.coords.x + 6.0f, mock_.coords.y, mock_.coords.z});
            return true;
        case 0x562E51A9867EED7DULL: // VEHICLE::SET_VEHICLE_FIXED
            mock_.vehicle_engine_health = 1.0f;
            return true;
        case 0x74B9AB107423A466ULL: // VEHICLE::SET_VEHICLE_ENGINE_HEALTH
            if (ctx.arg_cell_count >= 3) mock_.vehicle_engine_health = as_f32(ctx.arg_cells[2]);
            return true;
        case 0x116EA2F58A73CB9FULL: // VEHICLE::SET_VEHICLE_DIRT_LEVEL
            if (ctx.arg_cell_count >= 3) mock_.vehicle_dirt = as_f32(ctx.arg_cells[2]);
            return true;
        case 0x0E6AB09603F21411ULL: // WATER::_SET_GLOBAL_WATER_HEIGHT_OFFSET
            if (ctx.arg_cell_count >= 1) mock_.water_height_offset = as_f32(ctx.arg_cells[0]);
            return true;
        case 0x23FB56602FF3D27DULL: // MISC::SET_WIND_SPEED
            if (ctx.arg_cell_count >= 1) mock_.wind_speed = as_f32(ctx.arg_cells[0]);
            return true;
        case 0x73B58F071DF56F62ULL: // VEHICLE::DELETE_VEHICLE
            mock_.current_vehicle = {};
            return true;
        case 0x9DB903CF05D701C5ULL: // REQUEST_MODEL
            if (ctx.arg_cell_count >= 1) mock_.last_requested_model = ctx.arg_cells[0];
            return true;
        case 0x622A2E49ED7C4747ULL: // HAS_MODEL_LOADED
            ctx.return_cells[0] = 1ULL;
            return true;
        case 0x895CEAF912BFC7FFULL: // SET_PLAYER_MODEL
            if (ctx.arg_cell_count >= 2) mock_.player_model = ctx.arg_cells[1];
            return true;
        case 0xD742B065B5269106ULL: // SET_MODEL_AS_NO_LONGER_NEEDED
            return true;

        // WORLD
        case 0x3D4E6E6637D30DF7ULL: ctx.return_cells[0] = static_cast<uint64_t>(mock_.clock_hour); return true;
        case 0x47DC2440B1E9DDCEULL: ctx.return_cells[0] = static_cast<uint64_t>(mock_.clock_minute); return true;
        case 0x9D4A0F7F49EFE541ULL: ctx.return_cells[0] = static_cast<uint64_t>(mock_.clock_second); return true;
        case 0x04D21127C5AD3A60ULL: // SET_CLOCK_TIME
            if (ctx.arg_cell_count >= 3) {
                mock_.clock_hour = static_cast<int32_t>(ctx.arg_cells[0]) % 24;
                mock_.clock_minute = static_cast<int32_t>(ctx.arg_cells[1]) % 60;
                mock_.clock_second = static_cast<int32_t>(ctx.arg_cells[2]) % 60;
            }
            return true;
        case 0x6D40C881B2E5A6F3ULL: // PAUSE_CLOCK
            if (ctx.arg_cell_count >= 1) mock_.clock_paused = (ctx.arg_cells[0] != 0);
            return true;
        case 0xE140157F368C1995ULL: // _IS_CLOCK_PAUSED
            ctx.return_cells[0] = mock_.clock_paused ? 1ULL : 0ULL;
            return true;
        case 0xAF7AB7A9697D509FULL: // SET_TIME_SCALE
            if (ctx.arg_cell_count >= 1) mock_.time_scale = std::clamp(as_f32(ctx.arg_cells[0]), 0.05f, 1.0f);
            return true;
        case 0x5E2192A205C1C357ULL: // SET_CURR_WEATHER_STATE
        case 0x01F6A4A5A6E8B0E5ULL: // SET_WEATHER_TYPE
            if (ctx.arg_cell_count >= 1) mock_.weather_hash = static_cast<uint32_t>(ctx.arg_cells[0]);
            return true;
        case 0x247EEB5028B53208ULL: // _SET_WEATHER_TYPE_FROZEN
            if (ctx.arg_cell_count >= 1) mock_.weather_frozen = (ctx.arg_cells[0] != 0);
            return true;
        case 0x9001C33C7F5C670EULL: // CLEAR_OVERRIDE_WEATHER
        case 0xECE1B51627A201A3ULL: // CLEAR_WEATHER_TYPE_PERSIST
            mock_.weather_hash = 0;
            return true;
        case 0xAEF05F7FC9624A4DULL: // FORCE_LIGHTNING_FLASH
            ++mock_.lightning_count;
            return true;
        case 0x077EC09603F21411ULL: // _OVERRIDE_OCEAN_BEAUFORT_SCALE
            if (ctx.arg_cell_count >= 2) {
                mock_.ocean_beaufort = (ctx.arg_cells[1] != 0) ? static_cast<int32_t>(ctx.arg_cells[0]) : -1;
            }
            return true;
        case 0x20E10293D13ADD21ULL: // SET_PED_DENSITY_MULTIPLIER_THIS_FRAME
            if (ctx.arg_cell_count >= 1) mock_.ped_density = as_f32(ctx.arg_cells[0]);
            return true;
        case 0x03D84ECC9F9C8B14ULL: // SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME
        case 0x6F1E15F3E06E2BBBULL: // SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME
            if (ctx.arg_cell_count >= 1) mock_.veh_density = as_f32(ctx.arg_cells[0]);
            return true;
        case 0xC729E2B501205689ULL: // SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME
            if (ctx.arg_cell_count >= 1) mock_.parked_density = as_f32(ctx.arg_cells[0]);
            return true;
        case 0x15882A4EC477D569ULL: // CLEAR_AREA
        case 0x13EF4B1E67AE2185ULL: // CLEAR_AREA_OF_PEDS
            ++mock_.clear_area_count;
            return true;

        // CAMERA / RAYCAST / INSPECTOR MOCKS
        case 0xF467A691A6ACDFDFULL: // GET_GAMEPLAY_CAM_COORD
            set_vec3_packed(Vec3{mock_.coords.x, mock_.coords.y - 4.0f, mock_.coords.z + 1.5f});
            return true;
        case 0xA7D6A859FDAD2D4AULL: // GET_GAMEPLAY_CAM_ROT
            set_vec3_packed(Vec3{0.0f, 0.0f, mock_.heading_rad});
            return true;
        case 0x42E65B68B32C7387ULL: // DELETE_ENTITY
        case 0xF4F8302A9720DDC6ULL: // CHANGE_PLAYER_PED
        case 0x8028290CFD9E5C58ULL: // _CLONE_PED_ASYNC
        case 0xD3102DEA56E81C60ULL: // _TASK_START_SCENARIO_IN_PLACE_2
            return true;

        // VEHICLE CUSTOMS & ANTI-THEFT MOCKS
        case 0x3A33F4F946FA55EEULL: // SET_VEHICLE_MOD_KIT
        case 0x813BB26FB97959B2ULL: // _PRELOAD_MOD_ITEM_ASSET
        case 0xF8D9720AB9633C40ULL: // _ADD_MOD_ITEM_TO_VEHICLE
        case 0x6641A3E95C5A9BCFULL: // _APPLY_VEHICLE_PRESET_BY_HASH
        case 0x26C8AB6462ED073BULL: // _SET_TYRE_PRESET
        case 0x066BB7701A1F08A3ULL: // _SET_VEHICLE_TYRE_BULLETPROOF
        case 0xFD8A04887C6EC83BULL: // SET_VEHICLE_WHEELS_CAN_BREAK
        case 0x2D3301DFFC5A2B99ULL: // SUPPRESS_NEONS_ON_VEHICLE / _STOP_VEHICLE_ALARM
        case 0x627BE048D91DF1C7ULL: // _RESET_VEHICLE_NUMBER_PLATE_TEXT
        case 0x2B04D92D74EB602DULL: // LOWER_CONVERTIBLE_ROOF
        case 0x7B979FB614C5499EULL: // RAISE_CONVERTIBLE_ROOF
        case 0x742DDCA87B47E108ULL: // REQUEST_VEHICLE_HIGH_DETAIL_MODEL
        case 0x20040CD6E8318D64ULL: // _OVERRIDE_NITROUS_CAPACITY
        case 0xF8608BD96BB7A1E7ULL: // _SET_NITROUS_LEVEL
        case 0x27AF2B2CB362AC7BULL: // SET_PETROL_FRACTION
        case 0x6B5AE56CDDA2D72AULL: // SET_MIN_PETROL_FRACTION
        case 0xE645C63385285F13ULL: // SET_VEHICLE_NEEDS_TO_BE_HOTWIRED
        case 0xE0EF4FFB6A7C23C7ULL: // _SET_VEHICLE_NEEDS_KEYS
        case 0xEF7185CF3B34C7C6ULL: // _SET_VEHICLE_NEVER_UNLOCKS
        case 0xAF1B44ADE11A2AB3ULL: // SET_VEHICLE_ALARM
        case 0xBF4D48DAFE1A0EC1ULL: // _CLEAR_CUSTOM_VEHICLE_ACCESS_FLAGS
            return true;
        case 0x12C6863A44A5C057ULL: // SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER
            if (ctx.arg_cell_count >= 3) mock_.veh_owned_by_player = (ctx.arg_cells[2] != 0);
            return true;
        case 0x200DA36593CD037EULL: // SET_VEHICLE_IS_STOLEN
            if (ctx.arg_cell_count >= 3) mock_.veh_stolen = (ctx.arg_cells[2] != 0);
            return true;
        case 0xBAF45734DD937C4EULL: // _REMOVE_MOD_ITEM_FROM_VEHICLE
            if (ctx.arg_cell_count >= 3 && static_cast<uint32_t>(ctx.arg_cells[2]) == 0x77AA0001U) {
                mock_.veh_has_tracker = false;
            }
            return true;
        case 0x2E5604C482904422ULL: // _GET_MOD_SLOTS_FOR_VEHICLE
            if (ctx.arg_cell_count >= 3 && ctx.arg_cells[2] != 0) {
                auto* buf = reinterpret_cast<uint64_t*>(ctx.arg_cells[2]);
                constexpr uint32_t kMockSlots[] = {
                    0x538443BFU, // MOD_ENGINE (joaat32) -> placeholder; module accepts slot hashes
                    0x11000001U, // Engine
                    0x11000002U, // Brakes
                    0x11000003U, // Spoiler
                    0x11000004U, // Exhaust
                    0x55000000U, // Primary Paint
                    0x55000100U, // Secondary Paint
                };
                buf[0] = 7;
                for (size_t i = 0; i < 7; ++i) buf[1 + i] = kMockSlots[i];
            }
            return true;
        case 0x0E0FD900737C79F8ULL: // _GET_MOD_ITEMS_FOR_SLOT
            if (ctx.arg_cell_count >= 5 && ctx.arg_cells[3] != 0) {
                const uint32_t slot = static_cast<uint32_t>(ctx.arg_cells[2]);
                auto* buf = reinterpret_cast<uint64_t*>(ctx.arg_cells[3]);
                const size_t cnt = (slot == 0x55000000U || slot == 0x55000100U) ? 4 : 5;
                buf[0] = cnt;
                for (size_t i = 0; i < cnt; ++i) {
                    buf[1 + i] = static_cast<uint64_t>(slot + static_cast<uint32_t>(i + 1));
                }
            }
            return true;
        case 0xE51D7285C47A12D1ULL: // _GET_MOD_ITEMS_IN_SLOT_ON_VEHICLE
        case 0xA94B764BC661FD57ULL: // _GET_MOD_ITEMS_ON_VEHICLE
            return true;
        case 0x16622DEA083F0D14ULL: // _GET_MOD_KIT_ITEMS (emulates real RAGE9 1.0.2.1 scrArray out-pointer +0x20)
            if (ctx.arg_cell_count >= 3 && ctx.arg_cells[2] != 0) {
                struct MockScrArray {
                    uint64_t vtable;
                    uint32_t count;
                    uint32_t cap;
                    uint64_t stride;
                    uint64_t flags;
                    uint64_t tail_hdr;
                    uint32_t elems[2];
                };
                static const MockScrArray kMockKit{
                    0x7FF000001000ULL, 2U, 2U, 4ULL, 0x21ULL, 0x7FF000000500ULL, {0x99000001U, 0x99000002U}
                };
                auto* buf = reinterpret_cast<uint64_t*>(ctx.arg_cells[2]);
                buf[0] = reinterpret_cast<uint64_t>(&kMockKit);
            }
            return true;
        case 0x5F92584040AFFA8BULL: // _GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE
            if (ctx.arg_cell_count >= 3 && static_cast<uint32_t>(ctx.arg_cells[2]) == hash::joaat32("tracker")) {
                ctx.return_cells[0] = mock_.veh_has_tracker ? 0x77AA0001ULL : 0ULL;
            } else {
                ctx.return_cells[0] = 0ULL;
            }
            return true;
        case 0x40A1B1F0CA052032ULL: // _GET_VEHICLE_MOD_CATEGORY_FROM_ITEM
            ctx.return_cells[0] = 1ULL;
            return true;
        case 0xAC7E989CA0303B7AULL: // _GET_VEHICLE_MOD_ITEM_SLOT
            if (ctx.arg_cell_count >= 1 &&
                (static_cast<uint32_t>(ctx.arg_cells[0]) & 0xFFFF0000U) == 0x99000000U) {
                ctx.return_cells[0] = 0x11000005ULL;
            } else {
                ctx.return_cells[0] = 0ULL;
            }
            return true;
        case 0x2A3EF9B7C56C783AULL: // _IS_MOD_INSTALLED_ON_VEHICLE
            ctx.return_cells[0] = 1ULL;
            return true;
        case 0xC16C62D9131B10A7ULL: // _GET_POSSIBLE_PRESETS_FOR_VEHICLE
            if (ctx.arg_cell_count >= 3 && ctx.arg_cells[2] != 0) {
                auto* buf = reinterpret_cast<uint64_t*>(ctx.arg_cells[2]);
                buf[0] = 3;
                buf[1] = 0xAA000001ULL;
                buf[2] = 0xAA000002ULL;
                buf[3] = 0xAA000003ULL;
            }
            return true;
        case 0xCC9674C536710C5CULL: // _GET_PURCHASABLE_PAINT_RGB
            if (ctx.arg_cell_count >= 4) {
                const uint32_t item = static_cast<uint32_t>(ctx.arg_cells[0]);
                auto* r = reinterpret_cast<int32_t*>(ctx.arg_cells[1]);
                auto* g = reinterpret_cast<int32_t*>(ctx.arg_cells[2]);
                auto* b = reinterpret_cast<int32_t*>(ctx.arg_cells[3]);
                const uint32_t base = item & ~0xFFU;
                const uint32_t idx = item & 0xFFU;
                if ((base == 0x55000000U || base == 0x55000100U) && idx >= 1 && idx <= 4 && r && g && b) {
                    constexpr int32_t kRgb[4][3] = {
                        {12, 13, 16},     // Obsidian Black
                        {242, 244, 247},  // Alpine White
                        {242, 68, 152},   // Miami Vice Pink
                        {28, 108, 245},   // Electric Blue
                    };
                    *r = kRgb[idx - 1][0];
                    *g = kRgb[idx - 1][1];
                    *b = kRgb[idx - 1][2];
                    ctx.return_cells[0] = 1ULL;
                    return true;
                }
            }
            ctx.return_cells[0] = 0ULL;
            return true;

        // VISUALS & MISSION MOCKS
        case 0xDF6B189FEBC2F881ULL: // _SET_TIMECYCLE_MODIFIER_BY_HASH
        case 0x29CB6E04F1C0B50DULL: // CLEAR_TIMECYCLE_MODIFIER
        case 0x3AB3C0C80248B363ULL: // SET_TIMECYCLE_MODIFIER_STRENGTH
        case 0x4750A74C6472A2B3ULL: // _PLAY_ANIMPOSTFX_STACKHASH
        case 0xB39B02DE99A9F5F2ULL: // ANIMPOSTFX_STOP_ALL
        case 0x2F40D851A5AE175EULL: // SET_NIGHTVISION
        case 0x953D811632D7B1D0ULL: // _DISABLE_FAR_ARTIFICIAL_LIGHTS
        case 0x43ACC5F135472E82ULL: // SET_RADAR_ZOOM
        case 0x77262BD6D89991A6ULL: // SET_CAM_FOV
        case 0x1B95E258670B3C14ULL: // SET_MINIMAP_HIDE_FOW
        case 0x9388A28D14C34CC7ULL: // RESET_MINIMAP_FOW
        case 0x74C5D2DAF356C98EULL: // _SET_PLAYER_SPECIAL_ABILITY_METER
        case 0xD4EA5753445EBFF9ULL: // _SPECIAL_ABILITY_ACTIVATE
        case 0x5C6F8422C801AE63ULL: // _RESET_PLAYER_SPECIAL_ABILITY
        case 0x33D253FD995F1CE2ULL: // _SET_PERSCHAR_RELATIONSHIP_SCORE
        case 0x37A6A63FE57FA549ULL: // SET_MISSION_FLAG
            return true;

        // INVENTORY & CURRENCY MOCKS
        case 0x5C09919CEC2DCB5DULL: // _INVENTORY_GET_INVENTORY_ID_FROM_PED
        case 0x1D700EA3D8997483ULL: // _INVENTORY_GET_CHARACTER_INVENTORY_ID
            ctx.return_cells[0] = 1ULL;
            return true;
        case 0xF130826A5222E183ULL: // _INVENTORY_GET_ITEM_QUANTITY_IN_PATHSET
            if (ctx.arg_cell_count >= 3 && static_cast<uint32_t>(ctx.arg_cells[1]) == 0x7C407083U) {
                const uint32_t path = static_cast<uint32_t>(ctx.arg_cells[2]);
                if (path == 0x96F2DE61U) ctx.return_cells[0] = static_cast<uint64_t>(mock_.cash_wallet);
                else if (path == 0x545AA73AU) ctx.return_cells[0] = static_cast<uint64_t>(mock_.cash_bank);
                else if (path == 0xA1768710U) ctx.return_cells[0] = static_cast<uint64_t>(mock_.cash_stash);
                else ctx.return_cells[0] = 0ULL;
            }
            return true;
        case 0xCB938A84ADA7AA53ULL: // _ADD_INVENTORY_ITEM_TO_PED (ped(2), itemHash(1), guid*(1), qty(1))
            if (ctx.arg_cell_count >= 5 && static_cast<uint32_t>(ctx.arg_cells[2]) == 0x7C407083U) {
                const int64_t qty = static_cast<int32_t>(ctx.arg_cells[4]);
                mock_.cash_wallet = std::max<int64_t>(0, mock_.cash_wallet + qty);
                ctx.return_cells[0] = 1ULL;
            }
            return true;
        case 0x1CBAF3CD83359F0EULL: // _APPLY_INVENTORY_UPDATES
        case 0x3A4F8A203A40DC55ULL: // _INVENTORY_GET_CHARACTER_ROOT_GUID
        case 0x591D551A3AEFC4CCULL: // _STAT_LOG_MONEY_EARNED
            return true;
        case 0xE7A37576779202C1ULL: // INVENTORY_GET_GUID_FROM_ITEMID
            ctx.return_cells[0] = (mock_.cash_wallet > 0) ? 1ULL : 0ULL;
            return true;
        case 0x45784518C096EBA4ULL: // GET_PED_MONEY
            ctx.return_cells[0] = static_cast<uint64_t>(static_cast<uint32_t>(mock_.ped_money));
            return true;
        case 0x797B3E4A563769F1ULL: // SET_PED_MONEY
            if (ctx.arg_cell_count >= 3) {
                mock_.ped_money = static_cast<int32_t>(ctx.arg_cells[2] & 0xFFFFULL);
            }
            return true;
        default:
            return false;
    }
}

} // namespace nvi::rage
