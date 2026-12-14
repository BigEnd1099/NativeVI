// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/macro_engine.hpp"
#include "core/native_invoker.hpp"
#include "core/plugin_manager.hpp"
#include "input/input_manager.hpp"
#include "render/dx12_overlay.hpp"
#include "render/linear_ui.hpp"
#include <string>

namespace nvi::modules {

class SettingsModule {
public:
    void init(
        FeatureRegistry* reg,
        input::InputManager* input,
        render::Dx12Overlay* overlay,
        render::LinearUI* ui,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        const std::string& host_name,
        const std::string& build_name,
        bool one_copy_ok,
        core::MacroEngine* macros = nullptr,
        core::PluginManager* plugins = nullptr);

    void load_config();
    void save_config() const;
    [[nodiscard]] bool remember_options() const noexcept { return remember_options_; }

    void set_tick_perf_us(double avg_us, double max_us) noexcept {
        tick_avg_us_ = avg_us;
        tick_max_us_ = max_us;
    }

private:
    FeatureRegistry* reg_ = nullptr;
    input::InputManager* input_ = nullptr;
    render::Dx12Overlay* overlay_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::MacroEngine* macros_ = nullptr;
    core::PluginManager* plugins_ = nullptr;

    render::OverlayDisplayConfig disp_cfg_{};
    bool remember_last_page_ = true;
    bool remember_options_ = true;
    bool show_new_badges_ = true;
    bool ui_sounds_ = false;
    int locale_idx_ = 0;
    int theme_idx_ = 0;

    std::string host_name_;
    std::string build_name_;
    bool one_copy_ok_ = true;
    double tick_avg_us_ = 0.0;
    double tick_max_us_ = 0.0;
};

} // namespace nvi::modules
