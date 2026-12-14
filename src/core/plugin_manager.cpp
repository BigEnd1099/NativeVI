// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "core/plugin_manager.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include <cstdlib>
#include <cstring>

namespace nvi::core {

namespace {
struct PluginHostGlobals {
    FeatureRegistry* reg = nullptr;
    rage::NativeInvoker* inv = nullptr;
    OnlineGuard* online = nullptr;
    PluginManager::ToastFn toast;
} g_host;

NviPluginApiV1 g_plugin_api{};

void* host_alloc_impl(size_t bytes) {
    return std::malloc(bytes);
}

void host_free_impl(void* ptr) {
    std::free(ptr);
}

void log_msg_impl(int level, const char* utf8_msg) {
    if (!utf8_msg) return;
    if (level >= 3) NVI_LOG_ERROR("[Plugin] %s", utf8_msg);
    else if (level == 2) NVI_LOG_WARN("[Plugin] %s", utf8_msg);
    else NVI_LOG_INFO("[Plugin] %s", utf8_msg);
}

void notify_toast_impl(const char* title, const char* body, int severity) {
    if (!g_host.toast || !title || !body) return;
    g_host.toast(title, body, severity);
}

int32_t get_feature_impl(const char* key, float* out_value) {
    if (!g_host.reg || !key || !out_value) return NVI_STATUS_INVALID_ARG;
    return g_host.reg->get_value(key, *out_value) ? NVI_STATUS_OK : NVI_STATUS_UNSUPPORTED;
}

int32_t set_feature_impl(const char* key, float value) {
    if (!g_host.reg || !key) return NVI_STATUS_INVALID_ARG;
    return g_host.reg->set_value(key, value) ? NVI_STATUS_OK : NVI_STATUS_UNSUPPORTED;
}

int32_t invoke_action_u64_impl(const char* action_key, uint64_t arg_u64) {
    if (!g_host.reg || !action_key) return NVI_STATUS_INVALID_ARG;
    return g_host.reg->invoke_action(action_key, arg_u64) ? NVI_STATUS_OK : NVI_STATUS_UNSUPPORTED;
}

size_t list_capabilities_json_impl(char* out_buf, size_t out_cap) {
    if (!g_host.reg) return 0;
    const bool blocked = g_host.online && g_host.online->is_blocked();
    const std::string dump = g_host.reg->export_capabilities_json(blocked);
    const size_t needed = dump.size() + 1;
    if (out_buf && out_cap > 0) {
        const size_t copy_n = (needed <= out_cap) ? dump.size() : (out_cap - 1);
        std::memcpy(out_buf, dump.data(), copy_n);
        out_buf[copy_n] = '\0';
    }
    return needed;
}

int32_t invoke_native_raw_impl(
    uint64_t native_hash,
    const uint64_t* arg_cells,
    uint32_t arg_cell_count,
    uint64_t* out_cells,
    uint32_t out_cell_cap) {
    if (g_host.online && g_host.online->is_blocked()) return NVI_STATUS_DISABLED_ONLINE;
    if (!g_host.inv) return NVI_STATUS_UNAVAILABLE;
    if (arg_cell_count > rage::NativeCallContext::kMaxArgCells) return NVI_STATUS_INVALID_ARG;

    rage::NativeCallContext ctx{};
    for (uint32_t i = 0; i < arg_cell_count; ++i) {
        ctx.push_u64(arg_cells[i]);
    }
    if (!g_host.inv->invoke_guarded(native_hash, ctx)) {
        return NVI_STATUS_FAULTED;
    }
    if (out_cells && out_cell_cap > 0) {
        const uint32_t copy_n = (out_cell_cap < rage::NativeCallContext::kMaxRetCells)
            ? out_cell_cap : rage::NativeCallContext::kMaxRetCells;
        std::memcpy(out_cells, ctx.return_cells, copy_n * sizeof(uint64_t));
    }
    return NVI_STATUS_OK;
}
} // namespace

PluginManager::~PluginManager() {
    shutdown();
}

void PluginManager::init(
    FeatureRegistry* reg,
    rage::NativeInvoker* inv,
    OnlineGuard* online,
    ToastFn toast) {
    g_host.reg = reg;
    g_host.inv = inv;
    g_host.online = online;
    g_host.toast = std::move(toast);
}

void PluginManager::reload_all() {
    shutdown();
    load_from_dir(paths::install_root() / L"plugins");
    load_from_dir(paths::user_data_root() / L"plugins");
}

size_t PluginManager::load_from_dir(const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return 0;
    }

    g_plugin_api = NviPluginApiV1{};
    g_plugin_api.struct_size = sizeof(g_plugin_api);
    g_plugin_api.api_version = NATIVEVI_PLUGIN_API_VERSION;
    g_plugin_api.host_alloc = &host_alloc_impl;
    g_plugin_api.host_free = &host_free_impl;
    g_plugin_api.log_msg = &log_msg_impl;
    g_plugin_api.notify_toast = &notify_toast_impl;
    g_plugin_api.get_feature = &get_feature_impl;
    g_plugin_api.set_feature = &set_feature_impl;
    g_plugin_api.invoke_action_u64 = &invoke_action_u64_impl;
    g_plugin_api.list_capabilities_json = &list_capabilities_json_impl;
    g_plugin_api.invoke_native_raw = &invoke_native_raw_impl;

    size_t loaded = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() != L".dll") continue;

        HMODULE mod = LoadLibraryW(entry.path().c_str());
        if (!mod) continue;

        auto init_fn = reinterpret_cast<NviPluginInitFn>(GetProcAddress(mod, "nvi_plugin_init"));
        if (!init_fn) {
            FreeLibrary(mod);
            continue;
        }

        NviPluginInfoV1 info{};
        info.struct_size = sizeof(info);
        if (init_fn(&g_plugin_api, &info) != NVI_STATUS_OK) {
            FreeLibrary(mod);
            continue;
        }

        PluginSlot slot;
        slot.module = mod;
        slot.info.name = info.name[0] ? info.name : paths::to_utf8(entry.path().stem());
        slot.info.version = info.version[0] ? info.version : "1.0.0";
        slot.info.author = info.author[0] ? info.author : "Community";
        slot.info.description = info.description;
        slot.info.path = entry.path();
        slot.on_tick = reinterpret_cast<NviPluginTickFn>(GetProcAddress(mod, "nvi_plugin_tick"));
        slot.on_shutdown = reinterpret_cast<NviPluginShutdownFn>(GetProcAddress(mod, "nvi_plugin_shutdown"));

        NVI_LOG_INFO("PluginManager: loaded '%s' v%s by %s",
                     slot.info.name.c_str(), slot.info.version.c_str(), slot.info.author.c_str());
        {
            std::lock_guard lock(mu_);
            plugins_.push_back(std::move(slot));
        }
        ++loaded;
    }
    return loaded;
}

void PluginManager::tick(double dt_seconds) {
    std::lock_guard lock(mu_);
    for (const auto& p : plugins_) {
        if (p.on_tick) p.on_tick(dt_seconds);
    }
}

void PluginManager::shutdown() {
    std::lock_guard lock(mu_);
    for (auto it = plugins_.rbegin(); it != plugins_.rend(); ++it) {
        if (it->on_shutdown) it->on_shutdown();
        if (it->module) FreeLibrary(it->module);
    }
    plugins_.clear();
}

std::vector<LoadedPluginInfo> PluginManager::loaded_plugins() const {
    std::lock_guard lock(mu_);
    std::vector<LoadedPluginInfo> out;
    out.reserve(plugins_.size());
    for (const auto& p : plugins_) out.push_back(p.info);
    return out;
}

} // namespace nvi::core
