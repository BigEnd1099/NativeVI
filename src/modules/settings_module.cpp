// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "modules/settings_module.hpp"
#include "common/i18n.hpp"
#include "common/ini_config.hpp"
#include "common/paths.hpp"
#include "render/theme.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nvi::modules {

void SettingsModule::init(
    FeatureRegistry* reg,
    input::InputManager* input,
    render::Dx12Overlay* overlay,
    render::LinearUI* ui,
    rage::NativeInvoker* inv,
    core::FiberScheduler* fibers,
    const std::string& host_name,
    const std::string& build_name,
    bool one_copy_ok,
    core::MacroEngine* macros,
    core::PluginManager* plugins) {
    reg_ = reg;
    input_ = input;
    overlay_ = overlay;
    ui_ = ui;
    inv_ = inv;
    fibers_ = fibers;
    macros_ = macros;
    plugins_ = plugins;
    host_name_ = host_name;
    build_name_ = build_name;
    one_copy_ok_ = one_copy_ok;

    load_config();

    reg_->register_page({"settings", "root", "menu.settings"});
    reg_->register_page({"settings_display", "settings", "settings.display"});
    reg_->register_page({"settings_hotkeys", "settings", "settings.hotkeys"});
    reg_->register_page({"settings_macros", "settings", "settings.macros"});
    reg_->register_page({"settings_plugins", "settings", "settings.plugins"});
    reg_->register_page({"settings_diag", "settings", "settings.diagnostics"});

    reg_->register_item({"settings.search_sub", "settings", "nav.search", "nav.search_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "search"});
    reg_->register_item({"settings.favourites_sub", "settings", "nav.favourites", "nav.favourites_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "favourites"});
    reg_->register_item({"settings.display_sub", "settings", "settings.display", "settings.display_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "settings_display"});
    reg_->register_item({"settings.hotkeys_sub", "settings", "settings.hotkeys", "settings.hotkeys_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "settings_hotkeys"});
    reg_->register_item({"settings.macros_sub", "settings", "settings.macros", "settings.macros_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "settings_macros"});
    reg_->register_item({"settings.plugins_sub", "settings", "settings.plugins", "settings.plugins_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "settings_plugins"});
    reg_->register_item({"settings.diag_sub", "settings", "settings.diagnostics", "settings.diagnostics_desc",
        FeatureKind::Submenu, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {}, {}, {}, "settings_diag"});

    // Language selector (dynamic runtime i18n)
    reg_->register_item({"settings.language", "settings", "settings.language", "settings.language_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 100.f, 1.f, "",
        [this]() { return static_cast<float>(locale_idx_); },
        [this](float v) {
            const auto locales = i18n::available_locales();
            if (locales.empty()) return;
            const int n = static_cast<int>(locales.size());
            locale_idx_ = ((static_cast<int>(std::lround(v)) % n) + n) % n;
            i18n::set_active_locale(locales[static_cast<size_t>(locale_idx_)].code);
            save_config();
        },
        {},
        [this]() -> std::string {
            const auto locales = i18n::available_locales();
            if (locales.empty()) return "en-US";
            const size_t idx = static_cast<size_t>(std::clamp(locale_idx_, 0, static_cast<int>(locales.size()) - 1));
            return locales[idx].display_name;
        },
        ""});

    reg_->register_item({"settings.reload_locales", "settings", "settings.reload_locales", "settings.reload_locales_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            const std::string cur = i18n::active_locale_code();
            i18n::refresh_locales();
            i18n::set_active_locale(cur);
            if (ui_) ui_->push_toast("i18n", i18n::tr("toast.locales_reloaded"), render::ToastSeverity::Success);
        }, {}, ""});

    reg_->register_item({"settings.clear_favourites", "settings", "settings.clear_favourites", "settings.clear_favourites_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (reg_) reg_->clear_favourites();
            if (ui_) ui_->push_toast(i18n::tr("nav.favourites"), i18n::tr("toast.favs_cleared"), render::ToastSeverity::Info);
        }, {}, ""});

    reg_->register_item({"settings.turn_all_off", "settings", "settings.turn_all_off", "settings.turn_all_off_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (reg_) reg_->turn_everything_off();
            if (ui_) ui_->push_toast(i18n::tr("menu.settings"), i18n::tr("toast.all_turned_off"), render::ToastSeverity::Info);
        }, {}, ""});

    // Display, Theme & HDR
    reg_->register_item({"settings.theme", "settings_display", "settings.theme", "settings.theme_desc",
        FeatureKind::EnumCycle, FeatureFlag::NewBadge, 0.f, 100.f, 1.f, "",
        [this]() { return static_cast<float>(theme_idx_); },
        [this](float v) {
            const auto list = render::ThemeManager::themes();
            if (list.empty()) return;
            const int n = static_cast<int>(list.size());
            theme_idx_ = ((static_cast<int>(std::lround(v)) % n) + n) % n;
            render::ThemeManager::set_active_theme(list[static_cast<size_t>(theme_idx_)].id);
            save_config();
        },
        {},
        [this]() -> std::string {
            const auto list = render::ThemeManager::themes();
            if (list.empty()) return "Linear Dark";
            const size_t idx = static_cast<size_t>(std::clamp(theme_idx_, 0, static_cast<int>(list.size()) - 1));
            return list[idx].display_name;
        }, ""});

    reg_->register_item({"settings.new_badges", "settings_display", "settings.new_badges", "settings.new_badges_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return show_new_badges_ ? 1.f : 0.f; },
        [this](float v) {
            show_new_badges_ = v > 0.5f;
            if (ui_) ui_->set_show_new_badges(show_new_badges_);
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.ui_sounds", "settings_display", "settings.ui_sounds", "settings.ui_sounds_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return ui_sounds_ ? 1.f : 0.f; },
        [this](float v) {
            ui_sounds_ = v > 0.5f;
            if (ui_) ui_->set_ui_sounds(ui_sounds_);
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.hdr_mode", "settings_display", "settings.hdr_mode", "settings.hdr_mode_desc",
        FeatureKind::EnumCycle, FeatureFlag::None, 0.f, 3.f, 1.f, "",
        [this]() { return static_cast<float>(static_cast<int>(disp_cfg_.hdr_mode)); },
        [this](float v) {
            int m = ((static_cast<int>(std::lround(v)) % 4) + 4) % 4;
            disp_cfg_.hdr_mode = static_cast<render::HdrOutputMode>(m);
            if (overlay_) overlay_->set_display_config(disp_cfg_);
            save_config();
        },
        {},
        [this]() -> std::string {
            switch (disp_cfg_.hdr_mode) {
                case render::HdrOutputMode::Auto:    return "Auto";
                case render::HdrOutputMode::Sdr:     return "SDR (sRGB)";
                case render::HdrOutputMode::Hdr10Pq: return "HDR10 (PQ)";
                case render::HdrOutputMode::ScRgb:   return "scRGB Linear";
            }
            return "Auto";
        },
        ""});

    reg_->register_item({"settings.paper_white", "settings_display", "settings.paper_white", "settings.paper_white_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, 80.f, 600.f, 10.f, "%.0f nits",
        [this]() { return disp_cfg_.paper_white_nits; },
        [this](float v) {
            disp_cfg_.paper_white_nits = std::clamp(v, 80.f, 600.f);
            if (overlay_) overlay_->set_display_config(disp_cfg_);
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.ui_scale", "settings_display", "settings.ui_scale", "settings.ui_scale_desc",
        FeatureKind::FloatSlider, FeatureFlag::None, 0.80f, 1.50f, 0.05f, "%.2fx",
        [this]() { return disp_cfg_.ui_scale; },
        [this](float v) {
            disp_cfg_.ui_scale = std::clamp(v, 0.80f, 1.50f);
            if (overlay_) overlay_->set_display_config(disp_cfg_);
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.ultrawide_edge", "settings_display", "settings.ultrawide_edge", "settings.ultrawide_edge_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return disp_cfg_.ultrawide_full_edge ? 1.f : 0.f; },
        [this](float v) {
            disp_cfg_.ultrawide_full_edge = v > 0.5f;
            if (overlay_) overlay_->set_display_config(disp_cfg_);
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.remember_page", "settings_display", "settings.remember_page", "settings.remember_page_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return remember_last_page_ ? 1.f : 0.f; },
        [this](float v) {
            remember_last_page_ = v > 0.5f;
            if (ui_) ui_->set_remember_last_page(remember_last_page_);
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.telemetry_pill", "settings_display", "settings.telemetry_pill", "settings.telemetry_pill_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return (ui_ && ui_->show_telemetry_bar()) ? 1.f : 0.f; },
        [this](float v) {
            if (ui_) ui_->set_show_telemetry_bar(v > 0.5f);
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.remember_options", "settings_display", "settings.remember_options", "settings.remember_options_desc",
        FeatureKind::Toggle, FeatureFlag::None, 0.f, 1.f, 1.f, "",
        [this]() { return remember_options_ ? 1.f : 0.f; },
        [this](float v) {
            remember_options_ = v > 0.5f;
            if (remember_options_ && reg_) reg_->save_persisted_state();
            save_config();
        }, {}, {}, ""});

    reg_->register_item({"settings.save_now", "settings_display", "settings.save_now", "settings.save_now_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (reg_) reg_->save_persisted_state();
            save_config();
            if (ui_) ui_->push_toast(i18n::tr("menu.settings"), i18n::tr("toast.options_saved"), render::ToastSeverity::Success);
        }, {}, ""});

    // Macros (.nvi) submenu
    reg_->register_item({"macros.reload", "settings_macros", "macros.reload", "macros.reload_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (macros_) macros_->reload_all();
            if (ui_) ui_->push_toast("Macros", i18n::tr("macros.reloaded"), render::ToastSeverity::Info);
        }, {}, ""});

    reg_->register_dynamic_page("settings_macros", [this]() -> std::vector<FeatureItem> {
        std::vector<FeatureItem> out;
        if (!macros_) return out;
        const auto list = macros_->macros();
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& m = list[i];
            FeatureItem it;
            it.id = "macros.run_" + m.id;
            it.page_id = "settings_macros";
            it.label_key = m.name;
            it.desc_key = m.description;
            it.kind = FeatureKind::Action;
            it.action = [this, i](uint64_t) {
                if (macros_) {
                    macros_->execute_macro(i, reg_, fibers_,
                        [this](const std::string& t, const std::string& b, int sev) {
                            if (ui_) ui_->push_toast(t, b, static_cast<render::ToastSeverity>(sev));
                        });
                }
            };
            it.dynamic_label = [n = m.steps.size()]() { return std::to_string(n) + " steps"; };
            out.push_back(std::move(it));
        }
        return out;
    });

    // Plugins submenu
    reg_->register_item({"plugins.reload", "settings_plugins", "plugins.reload", "plugins.reload_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (plugins_) plugins_->reload_all();
            if (ui_) ui_->push_toast("Plugins", i18n::tr("plugins.reloaded"), render::ToastSeverity::Info);
        }, {}, ""});

    reg_->register_dynamic_page("settings_plugins", [this]() -> std::vector<FeatureItem> {
        std::vector<FeatureItem> out;
        if (!plugins_) return out;
        const auto list = plugins_->loaded_plugins();
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& p = list[i];
            FeatureItem it;
            it.id = "plugins.info_" + std::to_string(i);
            it.page_id = "settings_plugins";
            it.label_key = p.name;
            it.desc_key = p.description.empty() ? p.author : p.description;
            it.kind = FeatureKind::Action;
            it.flags = FeatureFlag::ReadOnly;
            it.dynamic_label = [v = p.version]() { return "v" + v; };
            out.push_back(std::move(it));
        }
        return out;
    });

    // Host layer & WASD pass-through + hotkey rebinding rows
    reg_->register_item({"settings.host_layer", "settings_hotkeys", "settings.host_layer", "settings.host_layer_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "", {}, {}, {},
        [this]() -> std::string {
            return input_ ? std::string(input_->host_layer_name()) : "Standalone";
        }, ""});

    reg_->register_item({"settings.menu_keys_only", "settings_hotkeys", "settings.menu_keys_only", "settings.menu_keys_only_desc",
        FeatureKind::Toggle, FeatureFlag::NewBadge, 0.f, 1.f, 1.f, "",
        [this]() { return (input_ && input_->menu_keys_only()) ? 1.f : 0.f; },
        [this](float v) {
            if (input_) {
                input_->set_menu_keys_only(v > 0.5f);
                input_->save_keybinds();
            }
        }, {}, {}, ""});

    auto add_bind_row = [&](std::string id, std::string lbl_key, input::BindAction act) {
        reg_->register_item({std::move(id), "settings_hotkeys", std::move(lbl_key), "settings.hotkey_rebind_desc",
            FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
            [this, act](uint64_t) {
                if (input_) input_->begin_capture(act);
            },
            [this, act]() -> std::string {
                if (!input_) return "";
                if (input_->is_capturing() && input_->capturing_action() == act) {
                    return "[...]";
                }
                return input::InputManager::vk_name(input_->get_vk(act));
            },
            ""});
    };
    add_bind_row("settings.bind_menu", "bind.toggle_menu", input::BindAction::ToggleMenu);
    add_bind_row("settings.bind_noclip", "bind.noclip", input::BindAction::Noclip);
    add_bind_row("settings.bind_freecam", "bind.freecam", input::BindAction::FreeCam);
    add_bind_row("settings.bind_clean", "bind.clean_record", input::BindAction::CleanRecord);
    add_bind_row("settings.bind_heal", "bind.quick_heal", input::BindAction::QuickHeal);
    add_bind_row("settings.bind_wanted", "bind.clear_wanted", input::BindAction::ClearWanted);

    reg_->register_item({"settings.reset_hotkeys", "settings_hotkeys", "settings.reset_hotkeys", "settings.reset_hotkeys_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (input_) {
                input_->reset_defaults();
                input_->save_keybinds();
            }
        }, {}, ""});

    // Diagnostics (ReadOnly live readouts + Quarantine reset)
    reg_->register_item({"diag.host", "settings_diag", "diag.host", "diag.host_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "", {}, {}, {},
        [this]() { return host_name_ + " (" + build_name_ + ")"; }, ""});

    reg_->register_item({"diag.one_copy", "settings_diag", "diag.one_copy", "diag.one_copy_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "", {}, {}, {},
        [this]() { return std::string(one_copy_ok_ ? "OK (Single)" : "DUPLICATE"); }, ""});

    reg_->register_item({"diag.perf", "settings_diag", "diag.perf", "diag.perf_desc",
        FeatureKind::Action, FeatureFlag::ReadOnly, 0.f, 1.f, 1.f, "", {}, {}, {},
        [this]() {
            char buf[64]{};
            std::snprintf(buf, sizeof(buf), "%.1f / %.1f us", tick_avg_us_, tick_max_us_);
            return std::string(buf);
        }, ""});

    reg_->register_item({"diag.quarantine", "settings_diag", "diag.quarantine", "diag.quarantine_desc",
        FeatureKind::Action, FeatureFlag::None, 0.f, 1.f, 1.f, "", {}, {},
        [this](uint64_t) {
            if (inv_) inv_->clear_quarantine();
        },
        [this]() {
            const size_t n = inv_ ? inv_->quarantined_entries().size() : 0;
            return std::to_string(n) + " faulted";
        }, ""});
}

void SettingsModule::load_config() {
    cfg::IniConfig ini;
    if (ini.load(paths::config_ini_path())) {
        disp_cfg_.hdr_mode = static_cast<render::HdrOutputMode>(
            std::clamp<int>(static_cast<int>(ini.get_int("display", "hdr_mode", 0)), 0, 3));
        disp_cfg_.paper_white_nits = std::clamp(ini.get_float("display", "paper_white_nits", 203.0f), 80.f, 600.f);
        disp_cfg_.ui_scale = std::clamp(ini.get_float("display", "ui_scale", 1.0f), 0.80f, 1.50f);
        disp_cfg_.ultrawide_full_edge = ini.get_bool("display", "ultrawide_full_edge", false);
        remember_last_page_ = ini.get_bool("ui", "remember_last_page", true);
        remember_options_ = ini.get_bool("ui", "remember_options", true);
        show_new_badges_ = ini.get_bool("ui", "show_new_badges", true);
        ui_sounds_ = ini.get_bool("ui", "ui_sounds", false);

        const std::string theme_id = ini.get_string("ui", "theme", "linear_dark");
        if (render::ThemeManager::set_active_theme(theme_id)) {
            const auto tlist = render::ThemeManager::themes();
            for (size_t i = 0; i < tlist.size(); ++i) {
                if (tlist[i].id == theme_id) { theme_idx_ = static_cast<int>(i); break; }
            }
        }

        const std::string lang = ini.get_string("ui", "language", "en-US");
        if (i18n::set_active_locale(lang)) {
            const auto locales = i18n::available_locales();
            for (size_t i = 0; i < locales.size(); ++i) {
                if (locales[i].code == lang) { locale_idx_ = static_cast<int>(i); break; }
            }
        }
    }
    if (overlay_) overlay_->set_display_config(disp_cfg_);
    if (ui_) {
        ui_->set_remember_last_page(remember_last_page_);
        ui_->set_show_new_badges(show_new_badges_);
        ui_->set_ui_sounds(ui_sounds_);
    }
}

void SettingsModule::save_config() const {
    cfg::IniConfig ini;
    ini.set_int("display", "hdr_mode", static_cast<int>(disp_cfg_.hdr_mode));
    ini.set_float("display", "paper_white_nits", disp_cfg_.paper_white_nits);
    ini.set_float("display", "ui_scale", disp_cfg_.ui_scale);
    ini.set_bool("display", "ultrawide_full_edge", disp_cfg_.ultrawide_full_edge);
    ini.set_bool("ui", "remember_last_page", remember_last_page_);
    ini.set_bool("ui", "remember_options", remember_options_);
    ini.set_bool("ui", "show_new_badges", show_new_badges_);
    ini.set_bool("ui", "ui_sounds", ui_sounds_);
    ini.set_string("ui", "theme", render::ThemeManager::active_theme_id());
    ini.set_string("ui", "language", i18n::active_locale_code());
    ini.save(paths::config_ini_path());
}

} // namespace nvi::modules
