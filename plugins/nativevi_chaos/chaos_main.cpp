// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "nativevi/plugin_sdk.h"
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace {
NviPluginApiV1 g_api{};
bool g_has_api = false;
double g_elapsed = 0.0;
} // namespace

extern "C" __declspec(dllexport) int32_t nvi_plugin_init(const NviPluginApiV1* api, NviPluginInfoV1* out_info) {
    if (!api || api->struct_size < sizeof(NviPluginApiV1) || api->api_version != NATIVEVI_PLUGIN_API_VERSION || !out_info) {
        return NVI_STATUS_INVALID_ARG;
    }
    g_api = *api;
    g_has_api = true;

    std::snprintf(out_info->name, sizeof(out_info->name), "NativeVI Chaos Sample");
    std::snprintf(out_info->version, sizeof(out_info->version), "1.0.0");
    std::snprintf(out_info->author, sizeof(out_info->author), "NativeVI");
    std::snprintf(out_info->description, sizeof(out_info->description),
                  "Reference NativeVI SDK plugin exercising capability inspection and /MT heap safety.");

    // Exercise two-call capability catalog query + cross-CRT host_alloc/host_free
    if (api->list_capabilities_json && api->host_alloc && api->host_free) {
        const size_t needed = api->list_capabilities_json(nullptr, 0);
        if (needed > 0) {
            char* buf = static_cast<char*>(api->host_alloc(needed));
            if (buf) {
                api->list_capabilities_json(buf, needed);
                if (api->log_msg) {
                    char msg[96]{};
                    std::snprintf(msg, sizeof(msg), "Chaos plugin verified %zu-byte capability JSON via host_alloc", needed);
                    api->log_msg(1, msg);
                }
                api->host_free(buf);
            }
        }
    }
    return NVI_STATUS_OK;
}

extern "C" __declspec(dllexport) void nvi_plugin_tick(double dt_seconds) {
    g_elapsed += dt_seconds;
}

extern "C" __declspec(dllexport) void nvi_plugin_shutdown(void) {
    if (g_has_api && g_api.log_msg) {
        g_api.log_msg(1, "NativeVI Chaos Sample shutting down cleanly.");
    }
    g_has_api = false;
    g_api = NviPluginApiV1{};
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
    return TRUE;
}
