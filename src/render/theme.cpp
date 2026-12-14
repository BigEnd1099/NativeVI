// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "render/theme.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <mutex>

namespace nvi::render {

namespace {
std::mutex g_theme_mu;
ThemePalette g_active{};
std::vector<ThemePalette> g_themes;

uint8_t hex_nibble(char c) noexcept {
    if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(c - 'A' + 10);
    return 0;
}

uint8_t hex_byte(const char* p) noexcept {
    return static_cast<uint8_t>((hex_nibble(p[0]) << 4) | hex_nibble(p[1]));
}

uint32_t parse_hex_color(std::string_view sv, uint32_t fallback) noexcept {
    if (!sv.empty() && sv.front() == '#') sv.remove_prefix(1);
    if (sv.size() == 6) {
        const uint8_t r = hex_byte(sv.data());
        const uint8_t g = hex_byte(sv.data() + 2);
        const uint8_t b = hex_byte(sv.data() + 4);
        const uint8_t a = static_cast<uint8_t>((fallback >> 24) & 0xFF);
        return rgba_u32(r, g, b, a);
    }
    if (sv.size() == 8) {
        const uint8_t r = hex_byte(sv.data());
        const uint8_t g = hex_byte(sv.data() + 2);
        const uint8_t b = hex_byte(sv.data() + 4);
        const uint8_t a = hex_byte(sv.data() + 6);
        return rgba_u32(r, g, b, a);
    }
    return fallback;
}

ThemePalette load_theme_file(const std::filesystem::path& file) {
    ThemePalette pal;
    pal.id = file.stem().string();
    pal.display_name = pal.id;
    auto doc = json::parse_file(file);
    if (!doc || !doc->is_object()) return pal;

    if (const auto* idv = doc->find("id"); idv && !idv->as_string().empty()) {
        pal.id = idv->as_string();
    }
    if (const auto* nmv = doc->find("name"); nmv && !nmv->as_string().empty()) {
        pal.display_name = nmv->as_string();
    }
    const auto* colors = doc->find("colors");
    const json::Value* tbl = (colors && colors->is_object()) ? colors : &(*doc);
    auto rd = [&](const char* k, uint32_t& dst) {
        if (const auto* v = tbl->find(k)) {
            dst = parse_hex_color(v->as_string(), dst);
        }
    };
    rd("bg_backdrop", pal.bg_backdrop);
    rd("bg_panel", pal.bg_panel);
    rd("bg_header", pal.bg_header);
    rd("bg_row_sel", pal.bg_row_sel);
    rd("bg_row_alt", pal.bg_row_alt);
    rd("border_crisp", pal.border_crisp);
    rd("border_active", pal.border_active);
    rd("text_primary", pal.text_primary);
    rd("text_secondary", pal.text_secondary);
    rd("text_muted", pal.text_muted);
    rd("accent_primary", pal.accent_primary);
    rd("accent_success", pal.accent_success);
    rd("accent_warn", pal.accent_warn);
    rd("accent_danger", pal.accent_danger);
    return pal;
}

void ensure_loaded_locked() {
    if (!g_themes.empty()) return;
    g_themes.push_back(ThemePalette{});
    const auto dir = paths::assets_dir() / L"themes";
    std::error_code ec;
    if (std::filesystem::exists(dir, ec)) {
        std::vector<std::filesystem::path> files;
        for (const auto& ent : std::filesystem::directory_iterator(dir, ec)) {
            if (ent.is_regular_file() && ent.path().extension() == L".json") {
                files.push_back(ent.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto& f : files) {
            ThemePalette loaded = load_theme_file(f);
            bool replaced = false;
            for (auto& existing : g_themes) {
                if (existing.id == loaded.id) {
                    existing = loaded;
                    replaced = true;
                    break;
                }
            }
            if (!replaced) g_themes.push_back(std::move(loaded));
        }
    }
    for (const auto& t : g_themes) {
        if (t.id == g_active.id) {
            g_active = t;
            break;
        }
    }
}
} // namespace

void ThemeManager::refresh_themes() {
    std::lock_guard lock(g_theme_mu);
    g_themes.clear();
    ensure_loaded_locked();
}

bool ThemeManager::set_active_theme(std::string_view id) {
    std::lock_guard lock(g_theme_mu);
    ensure_loaded_locked();
    for (const auto& t : g_themes) {
        if (t.id == id) {
            g_active = t;
            return true;
        }
    }
    return false;
}

std::string ThemeManager::active_theme_id() {
    std::lock_guard lock(g_theme_mu);
    ensure_loaded_locked();
    return g_active.id;
}

const ThemePalette& ThemeManager::palette() noexcept {
    std::lock_guard lock(g_theme_mu);
    ensure_loaded_locked();
    return g_active;
}

std::vector<ThemePalette> ThemeManager::themes() {
    std::lock_guard lock(g_theme_mu);
    ensure_loaded_locked();
    return g_themes;
}

} // namespace nvi::render
