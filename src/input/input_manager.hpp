// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "input/nav_decoder.hpp"
#include <windows.h>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace nvi::input {

enum class BindAction : uint8_t {
    ToggleMenu = 0,
    Noclip = 1,
    FreeCam = 2,
    CleanRecord = 3,
    QuickHeal = 4,
    ClearWanted = 5,
    Count
};

enum class HostLayer : uint8_t {
    Standalone = 0,
    NativePC = 1,
    Larp = 2,
    Nerr = 3,
    Vodka = 4,
    MiniXS = 5,
    Bandaid = 6,
    Darner = 7
};

struct GamepadSnapshot {
    bool connected = false;
    bool using_gameinput = false;
    uint32_t buttons = 0; // bitmask of XInput/mapped buttons
    float lx = 0.f, ly = 0.f;
    float rx = 0.f, ry = 0.f;
    float lt = 0.f, rt = 0.f;
};

class InputManager {
public:
    void init();
    void shutdown();

    void load_keybinds();
    void save_keybinds() const;
    void reset_defaults();
    void apply_layer_defaults(HostLayer layer);

    [[nodiscard]] static HostLayer detect_host_layer_from_path(std::wstring_view exe_path);
    [[nodiscard]] static HostLayer detect_host_layer();
    [[nodiscard]] static const char* host_layer_name(HostLayer layer) noexcept;
    [[nodiscard]] HostLayer host_layer() const noexcept { return host_layer_; }
    [[nodiscard]] const char* host_layer_name() const noexcept { return host_layer_name(host_layer_); }

    void set_menu_keys_only(bool menu_only) noexcept { menu_keys_only_ = menu_only; }
    [[nodiscard]] bool menu_keys_only() const noexcept { return menu_keys_only_; }

    // Called from WndProc hook on window thread. Returns true if message is consumed by InputGate.
    bool handle_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool menu_open, bool search_focused, bool cursor_mode);

    // Called once per frame / script tick to update XInput / GameInput / SDL3 state and emit nav events
    void poll_gamepad();
    bool filter_xinput_state(void* xinput_state_inout, bool menu_open) const;

    // Hotkey capture mode for Settings -> Hotkeys
    void begin_capture(BindAction action);
    [[nodiscard]] bool is_capturing() const noexcept { return capturing_; }
    [[nodiscard]] BindAction capturing_action() const noexcept { return capture_target_; }
    void cancel_capture() noexcept { capturing_ = false; }

    [[nodiscard]] int get_vk(BindAction action) const noexcept;
    void set_vk(BindAction action, int vk);
    [[nodiscard]] static std::string vk_name(int vk);

    // Rising-edge queries (thread-safe queues drained by UI/modules)
    [[nodiscard]] bool consume_action_pressed(BindAction action);
    [[nodiscard]] std::vector<NavEvent> drain_nav_events();
    [[nodiscard]] bool is_key_down(int vk) const noexcept;
    [[nodiscard]] bool last_input_was_gamepad() const noexcept { return last_was_gamepad_; }
    [[nodiscard]] GamepadSnapshot gamepad() const noexcept { return gp_; }

    // Set by LinearUI so InputGate knows when to suppress menu keys vs allow WASD driving
    void set_gate_state(bool menu_open, bool search_focused, bool cursor_mode) noexcept;

private:
    void push_nav(NavEvent ev);
    void poll_xinput(GamepadSnapshot& out);
    void poll_gameinput(GamepadSnapshot& out);
    void poll_keyboard_fallback();

    int binds_[static_cast<size_t>(BindAction::Count)]{};
    bool key_down_[256]{};
    bool fb_key_down_[256]{};
    uint64_t last_wndproc_vk_ms_[256]{};
    uint64_t fb_repeat_next_ms_[256]{};
    bool prev_action_down_[static_cast<size_t>(BindAction::Count)]{};
    bool action_triggered_[static_cast<size_t>(BindAction::Count)]{};
    bool prev_gp_toggle_combo_ = false;
    uint32_t prev_gp_buttons_ = 0;

    bool capturing_ = false;
    BindAction capture_target_ = BindAction::ToggleMenu;
    bool menu_open_ = false;
    bool search_focused_ = false;
    bool cursor_mode_ = false;
    bool last_was_gamepad_ = false;
    HostLayer host_layer_ = HostLayer::Standalone;
    bool menu_keys_only_ = true;
    bool wndproc_saw_keyboard_ = false;

    GamepadSnapshot gp_{};
    std::mutex nav_mutex_;
    std::vector<NavEvent> nav_queue_;

    // Dynamic system DLL handles (never recurse into our own proxy)
    HMODULE sys_xinput_ = nullptr;
    HMODULE sys_gameinput_ = nullptr;
    void* gameinput_iface_ = nullptr;
};

} // namespace nvi::input
