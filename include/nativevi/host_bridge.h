// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define NATIVEVI_HOST_BRIDGE_VERSION 1u

typedef enum NviHostKind {
    NVI_HOST_UNKNOWN = 0,
    NVI_HOST_STANDALONE = 1,
    NVI_HOST_VICEHOOK = 2,
    NVI_HOST_VISE = 3,
    NVI_HOST_PREVIEW = 4
} NviHostKind;

// Function pointers optionally exported by ViceHook.dll (resolved dynamically by NativeVI.asi)
typedef struct NviViceHookTable {
    void     (*nativeInit)(uint64_t hash);
    void     (*nativePush64)(uint64_t val);
    uint64_t* (*nativeCall)(void);
    int      (*nativeExists)(uint64_t hash);
    uintptr_t (*getGameBase)(void);
    uint32_t (*getGameVersion)(void);
    void     (*blockGameInput)(int block);
    void     (*showNotification)(const char* text);
    int      (*spawnObject)(uint64_t model_hash, const float* pos_xyz, uint64_t* out_handle16);
    int      (*spawnPed)(uint64_t model_hash, const float* pos_xyz, float heading, uint64_t* out_handle16);
    int      (*spawnVehicle)(uint64_t model_hash, const float* pos_xyz, float heading, uint64_t* out_handle16);
} NviViceHookTable;

// Function pointers optionally provided by VISE ABI 1.1
typedef struct NviViseBridgeTable {
    int32_t (*invoke_native)(uint64_t hash, uint64_t* args, uint32_t arg_count, uint64_t* rets, uint32_t ret_cap);
    void    (*log_line)(int level, const char* msg);
} NviViseBridgeTable;

// Passed from resident NativeVI.asi (or NativeVI_Preview.exe) into hot-reloadable NativeVI_Core.dll
typedef struct NviHostBridgeV1 {
    uint32_t struct_size;
    uint32_t bridge_version;
    uint32_t host_kind;       // NviHostKind
    uint32_t one_copy_ok;     // 1 if singleton mutex acquired cleanly
    const wchar_t* install_dir;
    void* swap_chain;         // IDXGISwapChain3* (may be null until first Present)
    void* command_queue;      // ID3D12CommandQueue* DIRECT (may be null until ExecuteCommandLists)
    void* game_hwnd;          // HWND (may be null until first Present)
    NviViceHookTable vicehook;
    NviViseBridgeTable vise;
} NviHostBridgeV1;

// Callbacks published by NativeVI_Core.dll back to NativeVI.asi's resident trampolines
typedef struct NviCoreCallbacksV1 {
    uint32_t struct_size;
    void (*on_script_tick)(double dt_seconds);
    void (*on_present)(void* swap_chain, void* direct_command_queue, uint32_t sync_interval, uint32_t flags);
    void (*on_before_resize)(void* swap_chain);
    void (*on_after_resize)(void* swap_chain);
    // Returns 1 if NativeVI handled/consumed the message and it should NOT reach the game WndProc.
    int  (*on_wndproc)(void* hwnd, uint32_t msg, uintptr_t wparam, intptr_t lparam);
    // Returns 1 if menu is open & selective InputGate wants to suppress this VK/gamepad nav.
    int  (*should_block_xinput)(void* xinput_state_inout);
    void (*update_dx12_handles)(void* swap_chain, void* direct_command_queue, void* hwnd);
} NviCoreCallbacksV1;

typedef int32_t (*NviCoreInitFn)(const NviHostBridgeV1* bridge, NviCoreCallbacksV1* out_callbacks);
typedef void    (*NviCoreShutdownFn)(void);

#ifdef __cplusplus
}
#endif
