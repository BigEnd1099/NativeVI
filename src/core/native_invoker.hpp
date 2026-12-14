// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "nativevi/host_bridge.h"
#include <cstdint>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nvi::rage {

struct alignas(16) EntityHandle {
    uint64_t lo = 0;
    uint64_t hi = 0;

    [[nodiscard]] constexpr bool valid() const noexcept { return lo != 0 || hi != 0; }
    constexpr bool operator==(const EntityHandle&) const noexcept = default;
};

struct Vec3 {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;
};

// Bounds-checked RAGE9 VM call context (8-byte cells; EntityHandle = 2 cells; Vec3 = 2 or 3 cells).
struct alignas(16) NativeCallContext {
    static constexpr uint32_t kMaxArgCells = 32;
    static constexpr uint32_t kMaxRetCells = 8;

    uint64_t return_cells[kMaxRetCells]{};
    uint32_t arg_cell_count = 0;
    uint32_t return_cell_count = 0;
    bool overflowed = false;
    uint64_t arg_cells[kMaxArgCells]{};

    void reset() noexcept {
        std::memset(return_cells, 0, sizeof(return_cells));
        arg_cell_count = 0;
        return_cell_count = 0;
        overflowed = false;
    }

    bool push_u64(uint64_t v) noexcept {
        if (arg_cell_count >= kMaxArgCells) { overflowed = true; return false; }
        arg_cells[arg_cell_count++] = v;
        return true;
    }
    bool push_u32(uint32_t v) noexcept { return push_u64(static_cast<uint64_t>(v)); }
    bool push_i32(int32_t v) noexcept  { return push_u64(static_cast<uint64_t>(static_cast<uint32_t>(v))); }
    bool push_bool(bool v) noexcept    { return push_u64(v ? 1ULL : 0ULL); }
    bool push_f32(float v) noexcept {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        return push_u64(static_cast<uint64_t>(bits));
    }
    bool push_handle(EntityHandle h) noexcept {
        if (arg_cell_count + 2 > kMaxArgCells) { overflowed = true; return false; }
        arg_cells[arg_cell_count++] = h.lo;
        arg_cells[arg_cell_count++] = h.hi;
        return true;
    }
    // Packed 2-cell RAGE9 vector3 (x|y in cell 0, z|0 in cell 1)
    bool push_vec3_packed(Vec3 v) noexcept {
        if (arg_cell_count + 2 > kMaxArgCells) { overflowed = true; return false; }
        uint32_t xb = 0, yb = 0, zb = 0;
        std::memcpy(&xb, &v.x, 4);
        std::memcpy(&yb, &v.y, 4);
        std::memcpy(&zb, &v.z, 4);
        arg_cells[arg_cell_count++] = static_cast<uint64_t>(xb) | (static_cast<uint64_t>(yb) << 32);
        arg_cells[arg_cell_count++] = static_cast<uint64_t>(zb);
        return true;
    }
    // Unpacked 3-cell float args (e.g. HUD::_SET_NEW_WAYPOINT_AT_COORD)
    bool push_vec3_unpacked(Vec3 v) noexcept {
        if (arg_cell_count + 3 > kMaxArgCells) { overflowed = true; return false; }
        return push_f32(v.x) && push_f32(v.y) && push_f32(v.z);
    }

    [[nodiscard]] int32_t result_i32() const noexcept { return static_cast<int32_t>(return_cells[0] & 0xFFFFFFFFULL); }
    [[nodiscard]] uint32_t result_u32() const noexcept { return static_cast<uint32_t>(return_cells[0] & 0xFFFFFFFFULL); }
    [[nodiscard]] uint64_t result_u64() const noexcept { return return_cells[0]; }
    [[nodiscard]] bool result_bool() const noexcept { return (return_cells[0] & 0xFFULL) != 0; }
    [[nodiscard]] float result_f32() const noexcept {
        const uint32_t bits = static_cast<uint32_t>(return_cells[0] & 0xFFFFFFFFULL);
        float out = 0.f;
        std::memcpy(&out, &bits, sizeof(out));
        return out;
    }
    [[nodiscard]] EntityHandle result_handle() const noexcept { return EntityHandle{return_cells[0], return_cells[1]}; }
    [[nodiscard]] Vec3 result_vec3_packed() const noexcept {
        const uint32_t xb = static_cast<uint32_t>(return_cells[0] & 0xFFFFFFFFULL);
        const uint32_t yb = static_cast<uint32_t>(return_cells[0] >> 32);
        const uint32_t zb = static_cast<uint32_t>(return_cells[1] & 0xFFFFFFFFULL);
        Vec3 out;
        std::memcpy(&out.x, &xb, 4);
        std::memcpy(&out.y, &yb, 4);
        std::memcpy(&out.z, &zb, 4);
        return out;
    }
};

enum class InvokeBackend : uint8_t {
    None = 0,
    MockPreview = 1,
    ViceHook = 2,
    ViseAbi11 = 3,
    StandaloneRva = 4
};

// Mock world state used by NativeVI_Preview.exe & unit tests
struct MockWorldState {
    EntityHandle player_ped{0x0000000000010001ULL, 0x0000000100000001ULL};
    uint64_t player_model = 0xC2EF4E3028B7EF11ULL; // player_zero
    Vec3 coords{-245.40f, -812.15f, 31.20f};
    float heading_rad = 0.78f;
    int32_t health = 200;
    int32_t max_health = 200;
    float armour_zones[6]{};
    bool invincible = false;
    bool visible = true;
    bool frozen = false;
    bool collision = true;
    bool can_ragdoll = true;
    int32_t wanted_level = 0;
    int32_t max_wanted_level = 6;
    bool police_ignore = false;
    bool everyone_ignore = false;

    int32_t clock_hour = 14;
    int32_t clock_minute = 30;
    int32_t clock_second = 0;
    bool clock_paused = false;
    float time_scale = 1.0f;
    uint32_t weather_hash = 0;
    bool weather_frozen = false;
    int32_t ocean_beaufort = -1;
    float ped_density = 1.0f;
    float veh_density = 1.0f;
    float parked_density = 1.0f;
    uint64_t last_requested_model = 0;
    uint32_t lightning_count = 0;
    uint32_t clear_area_count = 0;

    EntityHandle current_vehicle{};
    uint64_t last_spawned_vehicle = 0;
    uint64_t last_spawned_ped = 0;
    uint64_t last_spawned_object = 0;
    uint32_t spawned_vehicle_count = 0;
    uint32_t spawned_ped_count = 0;
    uint32_t spawned_object_count = 0;
    Vec3 waypoint_coords{412.0f, -620.0f, 28.5f};
    bool waypoint_active = true;
    float vehicle_engine_health = 1.0f;
    float vehicle_dirt = 0.0f;
    float water_height_offset = 0.0f;
    float wind_speed = 2.0f;

    int64_t cash_wallet = 4250;
    int64_t cash_bank = 18500;
    int64_t cash_stash = 1200;
    int32_t ped_money = 500;

    bool veh_owned_by_player = false;
    bool veh_stolen = true;
    bool veh_has_tracker = true;
};

struct QuarantineEntry {
    uint64_t hash = 0;
    uint32_t exception_code = 0;
    uintptr_t fault_addr = 0;
};

using NativeHandlerFn = void(*)(void* scr_native_call_ctx);

class NativeInvoker {
public:
    using FaultToastFn = std::function<void(uint64_t hash, uint32_t code)>;

    void configure(InvokeBackend backend, uintptr_t game_base, const NviHostBridgeV1* bridge);
    void set_fault_callback(FaultToastFn cb);

    void add_deny_hash(uint64_t hash);
    void register_rva_handler(uint64_t hash, uint32_t rva);
    void register_direct_handler(uint64_t hash, NativeHandlerFn fn);
    [[nodiscard]] bool has_native(uint64_t hash) const;

    bool invoke_guarded(uint64_t hash, NativeCallContext& ctx) noexcept;
    bool spawn_vehicle(uint64_t model_hash, Vec3 pos, float heading_rad, EntityHandle& out_handle) noexcept;
    bool spawn_ped(uint64_t model_hash, Vec3 pos, float heading_rad, EntityHandle& out_handle) noexcept;
    bool spawn_object(uint64_t model_hash, Vec3 pos, EntityHandle& out_handle) noexcept;

    [[nodiscard]] bool is_denylisted(uint64_t hash) const;
    [[nodiscard]] bool is_quarantined(uint64_t hash) const;
    [[nodiscard]] std::vector<QuarantineEntry> quarantined_entries() const;
    void clear_quarantine();

    [[nodiscard]] InvokeBackend backend() const noexcept { return backend_; }
    [[nodiscard]] MockWorldState& mock_state() noexcept { return mock_; }
    [[nodiscard]] const MockWorldState& mock_state() const noexcept { return mock_; }

    void tick_mock_simulation(double dt_seconds) noexcept;

private:
    bool invoke_mock(uint64_t hash, NativeCallContext& ctx) noexcept;

    mutable std::mutex mu_;
    InvokeBackend backend_ = InvokeBackend::None;
    uintptr_t game_base_ = 0;
    NviViceHookTable vicehook_{};
    NviViseBridgeTable vise_{};

    std::unordered_set<uint64_t> denylist_;
    std::unordered_map<uint64_t, QuarantineEntry> quarantine_;
    std::unordered_map<uint64_t, NativeHandlerFn> handlers_;
    FaultToastFn fault_cb_;
    MockWorldState mock_{};
    double mock_clock_accum_ = 0.0;
};

} // namespace nvi::rage
