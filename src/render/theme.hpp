// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nvi::render {

constexpr uint32_t rgba_u32(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) noexcept {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) |
            static_cast<uint32_t>(r);
}

struct ThemePalette {
    std::string id = "linear_dark";
    std::string display_name = "Linear Dark";

    uint32_t bg_backdrop   = rgba_u32(8, 9, 13, 246);
    uint32_t bg_panel      = rgba_u32(18, 18, 20, 250);
    uint32_t bg_header     = rgba_u32(13, 14, 18, 255);
    uint32_t bg_row_sel    = rgba_u32(32, 34, 42, 255);
    uint32_t bg_row_alt    = rgba_u32(14, 15, 19, 180);
    uint32_t border_crisp  = rgba_u32(35, 37, 42, 255);
    uint32_t border_active = rgba_u32(62, 66, 78, 255);
    uint32_t text_primary  = rgba_u32(244, 245, 248, 255);
    uint32_t text_secondary = rgba_u32(152, 157, 166, 255);
    uint32_t text_muted    = rgba_u32(96, 101, 112, 255);
    uint32_t accent_primary = rgba_u32(94, 106, 210, 255);
    uint32_t accent_success = rgba_u32(39, 166, 68, 255);
    uint32_t accent_warn    = rgba_u32(217, 155, 38, 255);
    uint32_t accent_danger  = rgba_u32(229, 72, 77, 255);
};

class ThemeManager {
public:
    static void refresh_themes();
    static bool set_active_theme(std::string_view id);
    [[nodiscard]] static std::string active_theme_id();
    [[nodiscard]] static const ThemePalette& palette() noexcept;
    [[nodiscard]] static std::vector<ThemePalette> themes();
};

} // namespace nvi::render
