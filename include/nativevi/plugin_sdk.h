// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NATIVEVI_PLUGIN_API_VERSION 1u

typedef enum NviStatus {
    NVI_STATUS_OK = 0,
    NVI_STATUS_QUEUED = 1,
    NVI_STATUS_UNSUPPORTED = -1,
    NVI_STATUS_UNAVAILABLE = -2,
    NVI_STATUS_DISABLED_ONLINE = -3,
    NVI_STATUS_INVALID_ARG = -4,
    NVI_STATUS_FAULTED = -5
} NviStatus;

typedef struct NviPluginInfoV1 {
    uint32_t struct_size;
    char name[64];
    char version[32];
    char author[64];
    char description[160];
} NviPluginInfoV1;

// Append-only C-ABI v1 for external NativeVI plugins.
// Because NativeVI builds with static CRT (/MT), plugins MUST NOT free host-allocated
// memory with their own CRT free() and MUST use host_alloc/host_free or caller-owned buffers.
typedef struct NviPluginApiV1 {
    uint32_t struct_size;
    uint32_t api_version;

    // Cross-CRT heap helpers (/MT safe)
    void* (*host_alloc)(size_t bytes);
    void  (*host_free)(void* ptr);

    // Logging & Toast notifications
    void (*log_msg)(int level, const char* utf8_msg);
    void (*notify_toast)(const char* title, const char* body, int severity);

    // FeatureRegistry access (thread-safe)
    int32_t (*get_feature)(const char* key, float* out_value);
    int32_t (*set_feature)(const char* key, float value);
    int32_t (*invoke_action_u64)(const char* action_key, uint64_t arg_u64);

    // Two-call or caller-buffer JSON capability catalog:
    // If out_buf == NULL or out_cap == 0, returns required bytes including NUL.
    size_t (*list_capabilities_json)(char* out_buf, size_t out_cap);

    // Guarded RAGE9 native invocation (script thread only).
    // arg_cells/out_cells are 8-byte VM cells; 16-byte entity handles occupy 2 cells.
    int32_t (*invoke_native_raw)(
        uint64_t native_hash,
        const uint64_t* arg_cells,
        uint32_t arg_cell_count,
        uint64_t* out_cells,
        uint32_t out_cell_cap);
} NviPluginApiV1;

typedef int32_t (*NviPluginInitFn)(const NviPluginApiV1* api, NviPluginInfoV1* out_info);
typedef void    (*NviPluginTickFn)(double dt_seconds);
typedef void    (*NviPluginShutdownFn)(void);

#ifdef __cplusplus
}
#endif
