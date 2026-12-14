// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <windows.h>
#include <cstdint>

namespace nvi::input {

enum class NavEvent : uint8_t {
    None = 0,
    Up,
    Down,
    Left,
    Right,
    PageUp,
    PageDown,
    Select,
    Back,
    Favourite,
    SearchFocus
};

// Decodes menu navigation deterministically from PS/2 Set 1 hardware scan codes + VKs.
// Ensures Numpad 8/2/4/6/5/0/- behaves identically with NumLock ON or NumLock OFF.
inline NavEvent decode_menu_nav_key(int vk, uint8_t scancode, bool extended, bool is_repeat) noexcept {
    if (!extended) {
        switch (scancode) {
            case 0x48: return NavEvent::Up;       // Numpad 8 / Up
            case 0x50: return NavEvent::Down;     // Numpad 2 / Down
            case 0x4B: return NavEvent::Left;     // Numpad 4 / Left
            case 0x4D: return NavEvent::Right;    // Numpad 6 / Right
            case 0x4C: return is_repeat ? NavEvent::None : NavEvent::Select; // Numpad 5 (even VK_CLEAR)
            case 0x52: return is_repeat ? NavEvent::None : NavEvent::Back;   // Numpad 0 (even VK_INSERT)
            case 0x4A: return is_repeat ? NavEvent::None : NavEvent::Back;   // Numpad -
            default: break;
        }
    }
    switch (vk) {
        case VK_UP:       return NavEvent::Up;
        case VK_DOWN:     return NavEvent::Down;
        case VK_LEFT:     return NavEvent::Left;
        case VK_RIGHT:    return NavEvent::Right;
        case VK_PRIOR:    return NavEvent::PageUp;
        case VK_NEXT:     return NavEvent::PageDown;
        case VK_RETURN:   return is_repeat ? NavEvent::None : NavEvent::Select;
        case VK_BACK:
        case VK_ESCAPE:
        case VK_SUBTRACT: return is_repeat ? NavEvent::None : NavEvent::Back;
        case VK_TAB:      return is_repeat ? NavEvent::None : NavEvent::Favourite;
        default:          return NavEvent::None;
    }
}

inline bool is_menu_nav_key(int vk, uint8_t scancode, bool extended) noexcept {
    return decode_menu_nav_key(vk, scancode, extended, false) != NavEvent::None;
}

} // namespace nvi::input
