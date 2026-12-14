// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "input/input_manager.hpp"
#include "common/ini_config.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include <Xinput.h>
#include <GameInput.h>
#ifndef NVI_HEADLESS_TESTS
#include <imgui.h>
#include <imgui_impl_win32.h>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <windowsx.h>

namespace nvi::input {

namespace {
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
using GameInputCreateFn = HRESULT(STDAPICALLTYPE*)(IGameInput**);

XInputGetStateFn g_sys_xinput_get_state = nullptr;

float normalize_stick(SHORT v, SHORT deadzone) noexcept {
    const float fv = static_cast<float>(v);
    if (std::fabs(fv) <= static_cast<float>(deadzone)) return 0.0f;
    const float sign = fv > 0.f ? 1.f : -1.f;
    return sign * std::clamp((std::fabs(fv) - deadzone) / (32767.0f - deadzone), 0.0f, 1.0f);
}

const char* bind_ini_key(BindAction a) noexcept {
    switch (a) {
        case BindAction::ToggleMenu:  return "toggle_menu";
        case BindAction::Noclip:      return "noclip";
        case BindAction::FreeCam:     return "freecam";
        case BindAction::CleanRecord: return "clean_record";
        case BindAction::QuickHeal:   return "quick_heal";
        case BindAction::ClearWanted: return "clear_wanted";
        default: return "unknown";
    }
}

std::wstring ascii_lower_w(std::wstring_view sv) {
    std::wstring out(sv);
    for (wchar_t& ch : out) {
        ch = static_cast<wchar_t>(std::towlower(ch));
    }
    return out;
}

} // namespace

HostLayer InputManager::detect_host_layer_from_path(std::wstring_view exe_path) {
    if (exe_path.empty()) return HostLayer::Standalone;
    const std::filesystem::path p(exe_path);
    const std::wstring exe = ascii_lower_w(p.filename().native());
    const std::wstring full = ascii_lower_w(p.native());

    if (exe == L"vodka.exe") return HostLayer::Vodka;
    if (exe == L"minixs.exe") return HostLayer::MiniXS;
    if (exe == L"bandaid.exe") return HostLayer::Bandaid;
    if (exe == L"darner.exe") return HostLayer::Darner;
    if (exe == L"game_scarlett_master.exe" || exe == L"gta6.exe") return HostLayer::NativePC;
    if (exe == L"larp.exe") {
        if (full.find(L"\\runtime\\bin\\") != std::wstring::npos ||
            full.find(L"/runtime/bin/") != std::wstring::npos ||
            full.find(L"nerr") != std::wstring::npos) {
            return HostLayer::Nerr;
        }
        std::error_code ec;
        const auto parent = p.parent_path();
        if (!parent.empty()) {
            if (std::filesystem::exists(parent / L"vodka-launcher.exe", ec) ||
                std::filesystem::exists(parent.parent_path() / L"vodka-launcher.exe", ec)) {
                return HostLayer::Vodka;
            }
            if (std::filesystem::exists(parent.parent_path() / L"NerrLauncher.exe", ec) ||
                std::filesystem::exists(parent.parent_path().parent_path() / L"NerrLauncher.exe", ec)) {
                return HostLayer::Nerr;
            }
        }
        return HostLayer::Larp;
    }
    return HostLayer::Standalone;
}

HostLayer InputManager::detect_host_layer() {
    wchar_t mod_path[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, mod_path, MAX_PATH) == 0) {
        return HostLayer::Standalone;
    }
    return detect_host_layer_from_path(mod_path);
}

const char* InputManager::host_layer_name(HostLayer layer) noexcept {
    switch (layer) {
        case HostLayer::Standalone: return "Standalone";
        case HostLayer::NativePC:   return "NativePC";
        case HostLayer::Larp:       return "larp";
        case HostLayer::Nerr:       return "Nerr";
        case HostLayer::Vodka:      return "Vodka";
        case HostLayer::MiniXS:     return "MiniXS";
        case HostLayer::Bandaid:    return "bandaid";
        case HostLayer::Darner:     return "darner";
    }
    return "Standalone";
}

void InputManager::init() {
    host_layer_ = detect_host_layer();
    reset_defaults();
    load_keybinds();
    NVI_LOG_INFO("InputManager: host_layer=%s, toggle=%s, noclip=%s, freecam=%s, clean=%s",
                 host_layer_name(host_layer_),
                 vk_name(get_vk(BindAction::ToggleMenu)).c_str(),
                 vk_name(get_vk(BindAction::Noclip)).c_str(),
                 vk_name(get_vk(BindAction::FreeCam)).c_str(),
                 vk_name(get_vk(BindAction::CleanRecord)).c_str());

    // Load System32 xinput1_4.dll explicitly so we never recurse into our proxy
    wchar_t sys_dir[MAX_PATH]{};
    if (GetSystemDirectoryW(sys_dir, MAX_PATH) > 0) {
        std::wstring xi = std::wstring(sys_dir) + L"\\xinput1_4.dll";
        sys_xinput_ = LoadLibraryExW(xi.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (sys_xinput_) {
            g_sys_xinput_get_state = reinterpret_cast<XInputGetStateFn>(GetProcAddress(sys_xinput_, "XInputGetState"));
        }
    }

    // Load Windows GameInput.dll dynamically if available (DualSense, DS4, modern Xbox pads)
    sys_gameinput_ = LoadLibraryExW(L"GameInput.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (sys_gameinput_) {
        auto create_fn = reinterpret_cast<GameInputCreateFn>(GetProcAddress(sys_gameinput_, "GameInputCreate"));
        IGameInput* gi = nullptr;
        if (create_fn && SUCCEEDED(create_fn(&gi)) && gi) {
            gameinput_iface_ = gi;
            NVI_LOG_INFO("InputManager: GameInput active alongside XInput");
        }
    }
}

void InputManager::shutdown() {
    if (gameinput_iface_) {
        static_cast<IGameInput*>(gameinput_iface_)->Release();
        gameinput_iface_ = nullptr;
    }
    if (sys_gameinput_) {
        FreeLibrary(sys_gameinput_);
        sys_gameinput_ = nullptr;
    }
    if (sys_xinput_) {
        g_sys_xinput_get_state = nullptr;
        FreeLibrary(sys_xinput_);
        sys_xinput_ = nullptr;
    }
}

void InputManager::apply_layer_defaults(HostLayer layer) {
    switch (layer) {
        case HostLayer::Nerr:
            binds_[static_cast<size_t>(BindAction::ToggleMenu)]  = VK_F5;
            binds_[static_cast<size_t>(BindAction::Noclip)]      = VK_F6;
            binds_[static_cast<size_t>(BindAction::FreeCam)]     = VK_HOME;
            binds_[static_cast<size_t>(BindAction::CleanRecord)] = VK_F8;
            break;
        case HostLayer::Larp:
        case HostLayer::Vodka:
        case HostLayer::Bandaid:
            binds_[static_cast<size_t>(BindAction::ToggleMenu)]  = VK_F4;
            binds_[static_cast<size_t>(BindAction::Noclip)]      = VK_END;
            binds_[static_cast<size_t>(BindAction::FreeCam)]     = VK_HOME;
            binds_[static_cast<size_t>(BindAction::CleanRecord)] = VK_F3;
            break;
        case HostLayer::MiniXS:
            binds_[static_cast<size_t>(BindAction::ToggleMenu)]  = VK_F4;
            binds_[static_cast<size_t>(BindAction::Noclip)]      = VK_END;
            binds_[static_cast<size_t>(BindAction::FreeCam)]     = VK_HOME;
            binds_[static_cast<size_t>(BindAction::CleanRecord)] = VK_F2;
            break;
        case HostLayer::Standalone:
        case HostLayer::NativePC:
        case HostLayer::Darner:
        default:
            binds_[static_cast<size_t>(BindAction::ToggleMenu)]  = VK_F4;
            binds_[static_cast<size_t>(BindAction::Noclip)]      = VK_F6;
            binds_[static_cast<size_t>(BindAction::FreeCam)]     = VK_F2;
            binds_[static_cast<size_t>(BindAction::CleanRecord)] = VK_F3;
            break;
    }
    binds_[static_cast<size_t>(BindAction::QuickHeal)]   = 0;
    binds_[static_cast<size_t>(BindAction::ClearWanted)] = 0;
}

void InputManager::reset_defaults() {
    apply_layer_defaults(host_layer_);
}

void InputManager::load_keybinds() {
    cfg::IniConfig ini;
    if (!ini.load(paths::keybinds_ini_path())) {
        save_keybinds();
        return;
    }
    menu_keys_only_ = ini.get_bool("input", "menu_keys_only", true);
    for (size_t i = 0; i < static_cast<size_t>(BindAction::Count); ++i) {
        const auto a = static_cast<BindAction>(i);
        const int def = binds_[i];
        binds_[i] = static_cast<int>(ini.get_int("hotkeys", bind_ini_key(a), def));
    }
}

void InputManager::save_keybinds() const {
    cfg::IniConfig ini;
    ini.set_bool("input", "menu_keys_only", menu_keys_only_);
    for (size_t i = 0; i < static_cast<size_t>(BindAction::Count); ++i) {
        const auto a = static_cast<BindAction>(i);
        ini.set_int("hotkeys", bind_ini_key(a), binds_[i]);
    }
    ini.save(paths::keybinds_ini_path());
}

void InputManager::begin_capture(BindAction action) {
    capturing_ = true;
    capture_target_ = action;
}

int InputManager::get_vk(BindAction action) const noexcept {
    return binds_[static_cast<size_t>(action)];
}

void InputManager::set_vk(BindAction action, int vk) {
    binds_[static_cast<size_t>(action)] = vk;
    save_keybinds();
}

std::string InputManager::vk_name(int vk) {
    if (vk <= 0) return "None";
    if (vk >= VK_F1 && vk <= VK_F24) {
        return "F" + std::to_string(vk - VK_F1 + 1);
    }
    switch (vk) {
        case VK_INSERT: return "Insert";
        case VK_DELETE: return "Delete";
        case VK_HOME: return "Home";
        case VK_END: return "End";
        case VK_PRIOR: return "PgUp";
        case VK_NEXT: return "PgDn";
        case VK_SPACE: return "Space";
        case VK_BACK: return "Backspace";
        case VK_TAB: return "Tab";
        case VK_RETURN: return "Enter";
        default: break;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::string(1, static_cast<char>(vk));
    }
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%02X", vk);
    return buf;
}

void InputManager::set_gate_state(bool menu_open, bool search_focused, bool cursor_mode) noexcept {
    menu_open_ = menu_open;
    search_focused_ = search_focused;
    cursor_mode_ = cursor_mode;
}

void InputManager::push_nav(NavEvent ev) {
    if (ev != NavEvent::None) {
        std::lock_guard<std::mutex> lock(nav_mutex_);
        nav_queue_.push_back(ev);
    }
}

bool InputManager::handle_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool menu_open, bool search_focused, bool cursor_mode) {
    set_gate_state(menu_open, search_focused, cursor_mode);

    const uint8_t scancode = static_cast<uint8_t>((lp >> 16) & 0xFF);
    const bool extended = (lp & (1LL << 24)) != 0;
    const bool is_repeat = (lp & (1LL << 30)) != 0;
    const bool is_key_down_msg = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
    const bool is_key_up_msg = (msg == WM_KEYUP || msg == WM_SYSKEYUP);

    // Allow clean exit / arrow selection from Search Input before ImGui processes typing keys
    if (menu_open && search_focused && is_key_down_msg) {
        const int vk = static_cast<int>(wp & 0xFF);
        if (vk == VK_ESCAPE && !is_repeat) { push_nav(NavEvent::Back); return true; }
        if (vk == VK_RETURN && !is_repeat) { push_nav(NavEvent::Select); return true; }
        if (vk == VK_UP)                   { push_nav(NavEvent::Up); return true; }
        if (vk == VK_DOWN)                 { push_nav(NavEvent::Down); return true; }
    }

#ifndef NVI_HEADLESS_TESTS
    if (ImGui::GetCurrentContext()) {
        if (search_focused || cursor_mode) {
            ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
        }
    }
#endif

    if (msg == WM_CHAR && menu_open && !search_focused) {
        if (wp == '\r' || wp == '\b' || wp == '\t' || wp == 0x1B || wp == '-' ||
            is_menu_nav_key(static_cast<int>(MapVirtualKeyW(scancode, MAPVK_VSC_TO_VK)), scancode, extended)) {
            return true;
        }
    }

    if (is_key_down_msg || is_key_up_msg) {
        const int vk = static_cast<int>(wp & 0xFF);
        const bool was_down = key_down_[vk];
        wndproc_saw_keyboard_ = true;
        key_down_[vk] = is_key_down_msg;
        fb_key_down_[vk] = is_key_down_msg;
        if (is_key_down_msg) {
            last_was_gamepad_ = false;
            const uint64_t now_ms = GetTickCount64();
            last_wndproc_vk_ms_[vk] = now_ms;
            if (!is_repeat) {
                fb_repeat_next_ms_[vk] = now_ms + 500ULL;
            }
        } else {
            fb_repeat_next_ms_[vk] = 0;
        }

        // Interactive hotkey capture
        if (capturing_ && is_key_down_msg && !is_repeat && !was_down) {
            if (vk == VK_ESCAPE || vk == VK_BACK) {
                capturing_ = false;
            } else if (vk == VK_DELETE) {
                set_vk(capture_target_, 0);
                capturing_ = false;
            } else if (vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU) {
                set_vk(capture_target_, vk);
                capturing_ = false;
            }
            return true;
        }

        // Check bound actions on rising edge (suppress hardware repeat)
        if (is_key_down_msg && !is_repeat && !was_down && !search_focused) {
            for (size_t i = 0; i < static_cast<size_t>(BindAction::Count); ++i) {
                if (binds_[i] > 0 && binds_[i] == vk) {
                    action_triggered_[i] = true;
                    return true;
                }
            }
        }

        // Ctrl+F shortcut to focus Search when menu is open
        if (menu_open && is_key_down_msg && !is_repeat && !was_down && vk == 'F' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            push_nav(NavEvent::SearchFocus);
            return true;
        }

        // Menu navigation keys via hardware scan-code + VK decoder (NumLock invariant)
        if (menu_open && !search_focused && is_key_down_msg) {
            const NavEvent nav = decode_menu_nav_key(vk, scancode, extended, is_repeat);
            if (nav != NavEvent::None) {
                push_nav(nav);
                return true;
            }
        }

        // Selective InputGate: when menu_keys_only_ is true, leave WASD / Space / Shift free for walking & driving unless searching!
        if (menu_open && (search_focused || !menu_keys_only_ || is_menu_nav_key(vk, scancode, extended))) {
            return true;
        }
    }

    if (msg == WM_MOUSEWHEEL && menu_open && !search_focused && !cursor_mode) {
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (delta > 0) {
            push_nav(NavEvent::Up);
            return true;
        }
        if (delta < 0) {
            push_nav(NavEvent::Down);
            return true;
        }
    }

    if (menu_open && cursor_mode && (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST)) {
        return true;
    }
    return false;
}

void InputManager::poll_xinput(GamepadSnapshot& out) {
    if (!g_sys_xinput_get_state) return;
    XINPUT_STATE st{};
    if (g_sys_xinput_get_state(0, &st) == ERROR_SUCCESS) {
        out.connected = true;
        out.buttons |= st.Gamepad.wButtons;
        out.lx = normalize_stick(st.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        out.ly = normalize_stick(st.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        out.rx = normalize_stick(st.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        out.ry = normalize_stick(st.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        out.lt = st.Gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? st.Gamepad.bLeftTrigger / 255.0f : 0.0f;
        out.rt = st.Gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? st.Gamepad.bRightTrigger / 255.0f : 0.0f;
    }
}

void InputManager::poll_gameinput(GamepadSnapshot& out) {
    auto* gi = static_cast<IGameInput*>(gameinput_iface_);
    if (!gi) return;
    IGameInputReading* reading = nullptr;
    if (FAILED(gi->GetCurrentReading(GameInputKindGamepad, nullptr, &reading)) || !reading) {
        return;
    }
    GameInputGamepadState st{};
    if (reading->GetGamepadState(&st)) {
        out.connected = true;
        out.using_gameinput = true;
        auto map_btn = [&](GameInputGamepadButtons gb, WORD xbit) {
            if ((st.buttons & gb) != GameInputGamepadNone) out.buttons |= xbit;
        };
        map_btn(GameInputGamepadDPadUp, XINPUT_GAMEPAD_DPAD_UP);
        map_btn(GameInputGamepadDPadDown, XINPUT_GAMEPAD_DPAD_DOWN);
        map_btn(GameInputGamepadDPadLeft, XINPUT_GAMEPAD_DPAD_LEFT);
        map_btn(GameInputGamepadDPadRight, XINPUT_GAMEPAD_DPAD_RIGHT);
        map_btn(GameInputGamepadA, XINPUT_GAMEPAD_A);
        map_btn(GameInputGamepadB, XINPUT_GAMEPAD_B);
        map_btn(GameInputGamepadX, XINPUT_GAMEPAD_X);
        map_btn(GameInputGamepadY, XINPUT_GAMEPAD_Y);
        map_btn(GameInputGamepadLeftShoulder, XINPUT_GAMEPAD_LEFT_SHOULDER);
        map_btn(GameInputGamepadRightShoulder, XINPUT_GAMEPAD_RIGHT_SHOULDER);
        map_btn(GameInputGamepadLeftThumbstick, XINPUT_GAMEPAD_LEFT_THUMB);
        map_btn(GameInputGamepadRightThumbstick, XINPUT_GAMEPAD_RIGHT_THUMB);

        auto dz = [](float v) { return std::fabs(v) < 0.18f ? 0.0f : v; };
        if (out.lx == 0.f) out.lx = dz(st.leftThumbstickX);
        if (out.ly == 0.f) out.ly = dz(st.leftThumbstickY);
        if (out.rx == 0.f) out.rx = dz(st.rightThumbstickX);
        if (out.ry == 0.f) out.ry = dz(st.rightThumbstickY);
        if (out.lt == 0.f) out.lt = st.leftTrigger;
        if (out.rt == 0.f) out.rt = st.rightTrigger;
    }
    reading->Release();
}

void InputManager::poll_keyboard_fallback() {
    // Once WndProc has delivered real keyboard messages, never double-fire via GetAsyncKeyState.
    if (wndproc_saw_keyboard_) return;

    HWND fg = GetForegroundWindow();
    if (!fg) return;
    DWORD fg_pid = 0;
    GetWindowThreadProcessId(fg, &fg_pid);
    if (fg_pid != GetCurrentProcessId()) return;

    const uint64_t now_ms = GetTickCount64();

    // Bound hotkeys fallback (only when WndProc never receives keyboard events)
    if (!capturing_ && !search_focused_) {
        for (size_t i = 0; i < static_cast<size_t>(BindAction::Count); ++i) {
            const int vk = binds_[i];
            if (vk <= 0 || vk >= 256) continue;
            if (now_ms - last_wndproc_vk_ms_[vk] <= 650) {
                fb_key_down_[vk] = key_down_[vk];
                continue;
            }
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !fb_key_down_[vk]) {
                last_was_gamepad_ = false;
                action_triggered_[i] = true;
            }
            fb_key_down_[vk] = down;
        }
    }

    if (!menu_open_ || search_focused_) return;

    struct NavKey { int vk; NavEvent ev; bool allow_repeat; };
    constexpr NavKey kNavKeys[] = {
        {VK_UP,       NavEvent::Up,       true},
        {VK_DOWN,     NavEvent::Down,     true},
        {VK_LEFT,     NavEvent::Left,     true},
        {VK_RIGHT,    NavEvent::Right,    true},
        {VK_NUMPAD8,  NavEvent::Up,       true},
        {VK_NUMPAD2,  NavEvent::Down,     true},
        {VK_NUMPAD4,  NavEvent::Left,     true},
        {VK_NUMPAD6,  NavEvent::Right,    true},
        {VK_PRIOR,    NavEvent::PageUp,   true},
        {VK_NEXT,     NavEvent::PageDown, true},
        {VK_RETURN,   NavEvent::Select,   false},
        {VK_NUMPAD5,  NavEvent::Select,   false},
        {VK_BACK,     NavEvent::Back,     false},
        {VK_ESCAPE,   NavEvent::Back,     false},
        {VK_NUMPAD0,  NavEvent::Back,     false},
        {VK_SUBTRACT, NavEvent::Back,     false},
        {VK_TAB,      NavEvent::Favourite, false},
    };
    for (const auto& nk : kNavKeys) {
        if (now_ms - last_wndproc_vk_ms_[nk.vk] <= 650) {
            fb_key_down_[nk.vk] = key_down_[nk.vk];
            continue;
        }
        const bool down = (GetAsyncKeyState(nk.vk) & 0x8000) != 0;
        if (down && !fb_key_down_[nk.vk]) {
            last_was_gamepad_ = false;
            push_nav(nk.ev);
            fb_repeat_next_ms_[nk.vk] = now_ms + 320;
        } else if (down && nk.allow_repeat && fb_repeat_next_ms_[nk.vk] > 0 && now_ms >= fb_repeat_next_ms_[nk.vk]) {
            push_nav(nk.ev);
            fb_repeat_next_ms_[nk.vk] = now_ms + 75;
        } else if (!down) {
            fb_repeat_next_ms_[nk.vk] = 0;
        }
        fb_key_down_[nk.vk] = down;
    }
}

void InputManager::poll_gamepad() {
    poll_keyboard_fallback();
    GamepadSnapshot next{};
    poll_xinput(next);
    poll_gameinput(next);
    gp_ = next;

    // Toggle menu combo: RB + D-Pad Right
    const bool combo = (next.buttons & XINPUT_GAMEPAD_RIGHT_SHOULDER) &&
                       (next.buttons & XINPUT_GAMEPAD_DPAD_RIGHT);
    if (combo && !prev_gp_toggle_combo_) {
        last_was_gamepad_ = true;
        action_triggered_[static_cast<size_t>(BindAction::ToggleMenu)] = true;
    }
    prev_gp_toggle_combo_ = combo;

    if (menu_open_ && !combo) {
        const uint32_t newly_pressed = next.buttons & ~prev_gp_buttons_;
        if (newly_pressed != 0) last_was_gamepad_ = true;
        if (newly_pressed & XINPUT_GAMEPAD_DPAD_UP)        push_nav(NavEvent::Up);
        if (newly_pressed & XINPUT_GAMEPAD_DPAD_DOWN)      push_nav(NavEvent::Down);
        if (newly_pressed & XINPUT_GAMEPAD_DPAD_LEFT)      push_nav(NavEvent::Left);
        if (newly_pressed & XINPUT_GAMEPAD_DPAD_RIGHT)     push_nav(NavEvent::Right);
        if (newly_pressed & XINPUT_GAMEPAD_LEFT_SHOULDER)  push_nav(NavEvent::PageUp);
        if (newly_pressed & XINPUT_GAMEPAD_RIGHT_SHOULDER) push_nav(NavEvent::PageDown);
        if (newly_pressed & XINPUT_GAMEPAD_A)              push_nav(NavEvent::Select);
        if (newly_pressed & XINPUT_GAMEPAD_B)              push_nav(NavEvent::Back);
        if (newly_pressed & XINPUT_GAMEPAD_Y)              push_nav(NavEvent::Favourite);
    }
    prev_gp_buttons_ = next.buttons;
}

bool InputManager::filter_xinput_state(void* xinput_state_inout, bool menu_open) const {
    if (!menu_open || !xinput_state_inout) return false;
    auto* st = static_cast<XINPUT_STATE*>(xinput_state_inout);
    constexpr WORD kMenuMask =
        XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN |
        XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT |
        XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_Y;
    st->Gamepad.wButtons &= ~kMenuMask;
    return true;
}

bool InputManager::consume_action_pressed(BindAction action) {
    const size_t idx = static_cast<size_t>(action);
    if (action_triggered_[idx]) {
        action_triggered_[idx] = false;
        return true;
    }
    return false;
}

std::vector<NavEvent> InputManager::drain_nav_events() {
    std::vector<NavEvent> out;
    std::lock_guard<std::mutex> lock(nav_mutex_);
    out.swap(nav_queue_);
    return out;
}

bool InputManager::is_key_down(int vk) const noexcept {
    if (vk <= 0 || vk >= 256) return false;
    return key_down_[vk] || ((GetAsyncKeyState(vk) & 0x8000) != 0);
}

} // namespace nvi::input
