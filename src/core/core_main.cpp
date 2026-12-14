// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include <windows.h>

#include "nativevi/host_bridge.h"
#include "common/feature_registry.hpp"
#include "common/i18n.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/macro_engine.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "core/pe_scanner.hpp"
#include "core/plugin_manager.hpp"
#include "data/catalog_loader.hpp"
#include "input/input_manager.hpp"
#include "modules/animations_module.hpp"
#include "modules/creator_module.hpp"
#include "modules/inspector_module.hpp"
#include "modules/mission_module.hpp"
#include "modules/peds_module.hpp"
#include "modules/player_module.hpp"
#include "modules/root_menu.hpp"
#include "modules/settings_module.hpp"
#include "modules/teleport_module.hpp"
#include "modules/vehicle_options_module.hpp"
#include "modules/vehicle_spawn_module.hpp"
#include "modules/visuals_module.hpp"
#include "modules/wardrobe_module.hpp"
#include "modules/weapons_module.hpp"
#include "modules/world_module.hpp"
#include "render/dx12_overlay.hpp"
#include "render/linear_ui.hpp"
#include "render/theme.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

namespace {

struct CoreRuntime {
    NviHostBridgeV1 bridge{};
    nvi::FeatureRegistry registry;
    nvi::core::OnlineGuard online;
    nvi::rage::NativeInvoker invoker;
    nvi::core::FiberScheduler fibers;
    nvi::core::MacroEngine macros;
    nvi::core::PluginManager plugins;
    nvi::input::InputManager input;
    nvi::render::Dx12Overlay overlay;
    nvi::render::LinearUI ui;

    nvi::data::CatalogLoader catalogs;

    nvi::modules::PlayerModule mod_player;
    nvi::modules::TeleportModule mod_teleport;
    nvi::modules::WeaponsModule mod_weapons;
    nvi::modules::VehicleSpawnModule mod_veh_spawn;
    nvi::modules::VehicleOptionsModule mod_veh_options;
    nvi::modules::WardrobeModule mod_wardrobe;
    nvi::modules::AnimationsModule mod_animations;
    nvi::modules::PedsModule mod_peds;
    nvi::modules::InspectorModule mod_inspector;
    nvi::modules::WorldModule mod_world;
    nvi::modules::VisualsModule mod_visuals;
    nvi::modules::MissionModule mod_mission;
    nvi::modules::CreatorModule mod_creator;
    nvi::modules::SettingsModule mod_settings;

    std::string host_name = "Standalone";
    std::string build_name = "Unknown";
    double qpc_freq = 1.0;
    double tick_sum_us = 0.0;
    double tick_max_us = 0.0;
    uint32_t tick_samples = 0;
};

std::unique_ptr<CoreRuntime> g_rt;

void load_denylist(nvi::rage::NativeInvoker& inv) {
    const auto p = nvi::paths::assets_dir() / L"profiles" / L"denylist.json";
    auto doc = nvi::json::parse_file(p);
    if (!doc || !doc->is_object()) return;
    if (const auto* arr = doc->find("deny_hashes"); arr && arr->is_array()) {
        for (const auto& entry : arr->as_array()) {
            const uint64_t h = entry.as_u64(0);
            if (h != 0) inv.add_deny_hash(h);
        }
    }
}

void cb_on_script_tick(double dt_seconds) {
    if (!g_rt) return;

    LARGE_INTEGER t0{}, t1{};
    QueryPerformanceCounter(&t0);

    // Poll gamepad & process action hotkeys
    g_rt->input.poll_gamepad();

    if (g_rt->input.consume_action_pressed(nvi::input::BindAction::ToggleMenu)) {
        if (g_rt->ui.is_clean_record()) {
            g_rt->ui.set_clean_record_mode(false);
            g_rt->ui.set_open(true);
        } else {
            g_rt->ui.toggle_open();
        }
    }
    if (g_rt->input.consume_action_pressed(nvi::input::BindAction::CleanRecord)) {
        g_rt->ui.set_clean_record_mode(!g_rt->ui.is_clean_record());
    }
    if (g_rt->input.consume_action_pressed(nvi::input::BindAction::Noclip)) {
        g_rt->mod_player.toggle_noclip();
        g_rt->ui.push_toast(
            "Noclip",
            g_rt->mod_player.telemetry().noclip_active ? "ON" : "OFF",
            nvi::render::ToastSeverity::Info);
    }
    if (g_rt->input.consume_action_pressed(nvi::input::BindAction::FreeCam)) {
        g_rt->mod_creator.toggle_freecam();
    }
    if (g_rt->input.consume_action_pressed(nvi::input::BindAction::QuickHeal)) {
        g_rt->mod_player.trigger_quick_heal();
    }
    if (g_rt->input.consume_action_pressed(nvi::input::BindAction::ClearWanted)) {
        g_rt->mod_player.trigger_clear_wanted();
    }

    const bool cursor_mode = !g_rt->ui.is_clean_record() && g_rt->mod_creator.cursor_inspector_active();
    g_rt->input.set_gate_state(g_rt->ui.is_open(), g_rt->ui.is_search_focused(), cursor_mode);

    // Mock simulation advance when running in NativeVI_Preview.exe
    if (g_rt->invoker.backend() == nvi::rage::InvokeBackend::MockPreview) {
        g_rt->invoker.tick_mock_simulation(dt_seconds);
    }

    // Run cooperative fiber tasks & gameplay modules
    g_rt->fibers.tick(dt_seconds);
    g_rt->mod_player.on_script_tick(dt_seconds);
    g_rt->mod_weapons.on_script_tick(dt_seconds);
    g_rt->mod_veh_options.on_script_tick(dt_seconds);
    g_rt->mod_wardrobe.on_script_tick(dt_seconds);
    g_rt->mod_inspector.on_script_tick(dt_seconds);
    g_rt->mod_peds.on_script_tick(dt_seconds);
    g_rt->mod_world.on_script_tick(dt_seconds);
    g_rt->mod_visuals.on_script_tick(dt_seconds);
    g_rt->mod_mission.on_script_tick(dt_seconds);
    g_rt->mod_creator.on_script_tick(dt_seconds);
    g_rt->plugins.tick(dt_seconds);

    // Publish double-buffered telemetry snapshot for render thread
    const auto pt = g_rt->mod_player.telemetry();
    const auto wt = g_rt->mod_world.telemetry();
    const auto vt = g_rt->mod_veh_options.telemetry();
    const auto& ms = g_rt->invoker.mock_state();
    nvi::render::TelemetrySnapshot snap{};
    snap.x = pt.coords.x;
    snap.y = pt.coords.y;
    snap.z = pt.coords.z;
    snap.heading_deg = pt.heading_rad * 57.2957795f;
    snap.clock_hour = wt.hour;
    snap.clock_minute = wt.minute;
    snap.wanted_level = pt.wanted_level;
    snap.health = pt.health;
    snap.max_health = pt.max_health;
    snap.total_armour = pt.total_armour;
    snap.time_scale = wt.time_scale;
    snap.water_offset = wt.water_offset;
    snap.noclip_active = pt.noclip_active;
    snap.freecam_active = g_rt->mod_creator.freecam_active();
    snap.cursor_inspector = cursor_mode;
    snap.in_vehicle = vt.in_vehicle;
    snap.speed_kmh = vt.speed_kmh;
    snap.speedometer_on = vt.speedometer_on;
    snap.speed_use_mph = vt.use_mph;
    snap.spawned_vehs = ms.spawned_vehicle_count;
    snap.spawned_peds = ms.spawned_ped_count;
    snap.spawned_props = g_rt->mod_creator.placed_count();
    snap.online_blocked = g_rt->online.is_blocked();
    snap.build_tag = g_rt->build_name;
    snap.host_tag = g_rt->host_name;
    g_rt->ui.update_telemetry(snap);

    QueryPerformanceCounter(&t1);
    const double us = static_cast<double>(t1.QuadPart - t0.QuadPart) * 1000000.0 / g_rt->qpc_freq;
    g_rt->tick_sum_us += us;
    if (us > g_rt->tick_max_us) g_rt->tick_max_us = us;
    if (++g_rt->tick_samples >= 60) {
        const double avg = g_rt->tick_sum_us / g_rt->tick_samples;
        g_rt->mod_settings.set_tick_perf_us(avg, g_rt->tick_max_us);
        g_rt->mod_mission.set_tick_perf_us(avg, g_rt->tick_max_us);
        g_rt->tick_sum_us = 0.0;
        g_rt->tick_max_us = 0.0;
        g_rt->tick_samples = 0;
    }
}

void cb_on_present(void* swap_chain, void* direct_command_queue, uint32_t, uint32_t) {
    if (!g_rt) return;
    g_rt->overlay.on_present(
        static_cast<IDXGISwapChain*>(swap_chain),
        static_cast<ID3D12CommandQueue*>(direct_command_queue),
        []() {
            return g_rt && (g_rt->ui.should_draw() ||
                (!g_rt->ui.is_clean_record() &&
                 (g_rt->mod_creator.cursor_inspector_active() || g_rt->mod_inspector.live_hud_active())));
        },
        [](uint32_t w, uint32_t h, float scale, bool uw) {
            if (g_rt) {
                g_rt->ui.draw(w, h, scale, uw,
                              g_rt->overlay.font_sans(),
                              g_rt->overlay.font_mono(),
                              g_rt->overlay.font_title(),
                              g_rt->overlay.font_section());
                if (!g_rt->ui.is_clean_record()) {
                    if (g_rt->mod_inspector.live_hud_active()) {
                        g_rt->mod_inspector.draw_inspector_hud(w, h, scale);
                    }
                    if (g_rt->mod_creator.cursor_inspector_active()) {
                        g_rt->mod_creator.draw_spooner_inspector(w, h, scale);
                    }
                }
            }
        });
}

void cb_on_before_resize(void*) {
    if (g_rt) g_rt->overlay.before_resize();
}

void cb_on_after_resize(void* swap_chain) {
    if (g_rt) g_rt->overlay.after_resize(static_cast<IDXGISwapChain*>(swap_chain));
}

int cb_on_wndproc(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp) {
    if (!g_rt) return 0;
    const bool cursor_mode = !g_rt->ui.is_clean_record() && g_rt->mod_creator.cursor_inspector_active();
    const bool consumed = g_rt->input.handle_wndproc(
        static_cast<HWND>(hwnd),
        static_cast<UINT>(msg),
        static_cast<WPARAM>(wp),
        static_cast<LPARAM>(lp),
        g_rt->ui.is_open(),
        g_rt->ui.is_search_focused(),
        cursor_mode);
    return consumed ? 1 : 0;
}

int cb_should_block_xinput(void* xinput_state_inout) {
    if (!g_rt) return 0;
    return g_rt->input.filter_xinput_state(xinput_state_inout, g_rt->ui.is_open()) ? 1 : 0;
}

void cb_update_dx12_handles(void*, void*, void*) {}

} // namespace

extern "C" __declspec(dllexport) int32_t nvi_core_init(
    const NviHostBridgeV1* bridge, NviCoreCallbacksV1* out_callbacks) {
    if (!bridge || bridge->struct_size < sizeof(NviHostBridgeV1) || !out_callbacks) {
        return -1;
    }

    auto rt = std::make_unique<CoreRuntime>();
    rt->bridge = *bridge;

    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    rt->qpc_freq = static_cast<double>(freq.QuadPart);

    nvi::paths::init(bridge->install_dir ? std::filesystem::path(bridge->install_dir) : std::filesystem::path{});
    nvi::log::init(false);
    nvi::i18n::refresh_locales();
    nvi::render::ThemeManager::refresh_themes();

    switch (static_cast<NviHostKind>(bridge->host_kind)) {
        case NVI_HOST_VICEHOOK:   rt->host_name = "ViceHook"; break;
        case NVI_HOST_VISE:       rt->host_name = "VISE"; break;
        case NVI_HOST_PREVIEW:    rt->host_name = "Preview"; break;
        default:                  rt->host_name = "Standalone"; break;
    }

    // Determine backend and match game build profile
    nvi::rage::InvokeBackend backend = nvi::rage::InvokeBackend::None;
    uintptr_t game_base = 0;
    if (bridge->host_kind == NVI_HOST_PREVIEW) {
        backend = nvi::rage::InvokeBackend::MockPreview;
        rt->build_name = "SIM-1.0.2.1";
    } else {
        std::vector<nvi::core::BuildProfile> profiles;
        nvi::core::PeScanner::load_profiles_from_dir(nvi::paths::assets_dir() / L"profiles", profiles);
        const auto matched = nvi::core::PeScanner::scan_for_profile(profiles);
        if (matched.found) {
            game_base = matched.base_address;
            rt->build_name = matched.matched_build;
            NVI_LOG_INFO("PeScanner matched build '%s' at 0x%llX (mapped=%d)",
                         matched.matched_build.c_str(),
                         static_cast<unsigned long long>(game_base),
                         matched.is_mapped_region ? 1 : 0);
        } else if (bridge->vicehook.getGameBase) {
            game_base = bridge->vicehook.getGameBase();
            rt->build_name = bridge->vicehook.getGameVersion ? std::to_string(bridge->vicehook.getGameVersion()) : "ViceHook";
        }

        if (bridge->host_kind == NVI_HOST_VICEHOOK && bridge->vicehook.nativeCall) {
            backend = nvi::rage::InvokeBackend::ViceHook;
        } else if (bridge->host_kind == NVI_HOST_VISE && bridge->vise.invoke_native) {
            backend = nvi::rage::InvokeBackend::ViseAbi11;
        } else if (game_base != 0) {
            backend = nvi::rage::InvokeBackend::StandaloneRva;
        }
    }

    rt->invoker.configure(backend, game_base, bridge);
    load_denylist(rt->invoker);
    rt->invoker.set_fault_callback([](uint64_t hash, uint32_t code) {
        if (!g_rt) return;
        char msg[96]{};
        std::snprintf(msg, sizeof(msg), "0x%016llX (0x%08X)", static_cast<unsigned long long>(hash), code);
        g_rt->ui.push_toast("SEH Quarantine", msg, nvi::render::ToastSeverity::Error);
    });

    rt->input.init();
    rt->catalogs.load_all();
    rt->macros.reload_all();
    nvi::modules::register_root_menu(rt->registry);

    rt->mod_player.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->input, &rt->ui);
    rt->mod_teleport.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui, &rt->catalogs);
    rt->mod_weapons.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui, &rt->catalogs);
    rt->mod_veh_spawn.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui, &rt->catalogs);
    rt->mod_veh_options.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->input, &rt->ui);
    rt->mod_wardrobe.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui);
    rt->mod_animations.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui, &rt->catalogs);
    rt->mod_peds.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui, &rt->catalogs);
    rt->mod_world.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online);
    rt->mod_visuals.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui, &rt->input);
    rt->mod_mission.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->input, &rt->ui, rt->host_name, rt->build_name);
    rt->mod_creator.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->input, &rt->ui, &rt->catalogs);
    rt->mod_inspector.init(&rt->registry, &rt->invoker, &rt->fibers, &rt->online, &rt->ui, &rt->catalogs, &rt->mod_creator);
    rt->mod_settings.init(
        &rt->registry, &rt->input, &rt->overlay, &rt->ui, &rt->invoker, &rt->fibers,
        rt->host_name, rt->build_name, bridge->one_copy_ok != 0, &rt->macros, &rt->plugins);

    rt->registry.load_favourites();
    if (rt->mod_settings.remember_options()) {
        rt->registry.load_persisted_state();
    }
    rt->plugins.init(&rt->registry, &rt->invoker, &rt->online,
        [](const std::string& t, const std::string& b, int sev) {
            if (g_rt) g_rt->ui.push_toast(t, b, static_cast<nvi::render::ToastSeverity>(sev));
        });
    rt->plugins.reload_all();
    rt->ui.init(&rt->registry, &rt->input);
    const bool is_hot_reload = (bridge->swap_chain != nullptr && bridge->host_kind != NVI_HOST_PREVIEW);
    rt->ui.set_open(bridge->host_kind == NVI_HOST_PREVIEW || is_hot_reload);
    rt->ui.push_toast(
        "NativeVI",
        is_hot_reload ? "NativeVI_Core hot-reloaded!" : nvi::i18n::tr("toast.ready"),
        nvi::render::ToastSeverity::Success);
    if (bridge->host_kind == NVI_HOST_VICEHOOK && bridge->vicehook.showNotification) {
        bridge->vicehook.showNotification(
            is_hot_reload ? "NativeVI_Core hot-reloaded!" : "NativeVI ready: press F4 or RB+Right");
    }

    g_rt = std::move(rt);

    out_callbacks->struct_size = sizeof(NviCoreCallbacksV1);
    out_callbacks->on_script_tick = &cb_on_script_tick;
    out_callbacks->on_present = &cb_on_present;
    out_callbacks->on_before_resize = &cb_on_before_resize;
    out_callbacks->on_after_resize = &cb_on_after_resize;
    out_callbacks->on_wndproc = &cb_on_wndproc;
    out_callbacks->should_block_xinput = &cb_should_block_xinput;
    out_callbacks->update_dx12_handles = &cb_update_dx12_handles;

    NVI_LOG_INFO("NativeVI_Core initialized (host=%s, build=%s, backend=%d)",
                 g_rt->host_name.c_str(), g_rt->build_name.c_str(), static_cast<int>(backend));
    return 0;
}

extern "C" __declspec(dllexport) void nvi_core_shutdown() {
    if (!g_rt) return;
    NVI_LOG_INFO("NativeVI_Core shutting down...");
    if (g_rt->mod_settings.remember_options()) {
        g_rt->registry.save_persisted_state();
    }
    g_rt->plugins.shutdown();
    g_rt->mod_creator.shutdown();
    g_rt->mod_inspector.shutdown();
    g_rt->mod_mission.shutdown();
    g_rt->mod_visuals.shutdown();
    g_rt->mod_wardrobe.shutdown();
    g_rt->mod_veh_options.shutdown();
    g_rt->mod_weapons.shutdown();
    g_rt->mod_player.shutdown();
    g_rt->mod_world.shutdown();
    g_rt->mod_settings.save_config();
    g_rt->fibers.shutdown();
    g_rt->overlay.shutdown();
    g_rt->input.shutdown();
    g_rt.reset();
    nvi::log::shutdown();
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
    return TRUE;
}
