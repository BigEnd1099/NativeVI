// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "nativevi/plugin_sdk.h"
#include "common/feature_registry.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace nvi::core {

struct LoadedPluginInfo {
    std::string name;
    std::string version;
    std::string author;
    std::string description;
    std::filesystem::path path;
};

class PluginManager {
public:
    using ToastFn = std::function<void(const std::string& title, const std::string& body, int severity)>;

    ~PluginManager();

    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        OnlineGuard* online,
        ToastFn toast = {});

    void reload_all();
    size_t load_from_dir(const std::filesystem::path& dir);
    void tick(double dt_seconds);
    void shutdown();

    [[nodiscard]] std::vector<LoadedPluginInfo> loaded_plugins() const;

private:
    struct PluginSlot {
        HMODULE module = nullptr;
        LoadedPluginInfo info;
        NviPluginTickFn on_tick = nullptr;
        NviPluginShutdownFn on_shutdown = nullptr;
    };

    mutable std::mutex mu_;
    std::vector<PluginSlot> plugins_;
};

} // namespace nvi::core
