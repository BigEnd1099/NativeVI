// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "input/input_manager.hpp"
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

struct ImFont;

namespace nvi::render {

struct TelemetrySnapshot {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float heading_deg = 0.0f;
    int32_t clock_hour = 0, clock_minute = 0;
    int32_t wanted_level = 0;
    int32_t health = 0, max_health = 0;
    float total_armour = 0.0f;
    float time_scale = 1.0f;
    float water_offset = 0.0f;
    bool noclip_active = false;
    bool freecam_active = false;
    bool cursor_inspector = false;
    bool in_vehicle = false;
    float speed_kmh = 0.0f;
    bool speedometer_on = false;
    bool speed_use_mph = false;
    uint32_t spawned_vehs = 0;
    uint32_t spawned_peds = 0;
    uint32_t spawned_props = 0;
    bool online_blocked = false;
    std::string build_tag = "1.0.2.1";
    std::string host_tag = "PREVIEW";
};

enum class ToastSeverity : uint8_t { Info = 0, Success = 1, Warn = 2, Error = 3 };

class LinearUI {
public:
    void init(FeatureRegistry* registry, input::InputManager* input);

    void toggle_open();
    void set_open(bool open);
    void set_clean_record_mode(bool clean);
    void set_remember_last_page(bool remember) noexcept { remember_last_page_ = remember; }

    [[nodiscard]] bool is_open() const noexcept { return open_ && !clean_record_; }
    [[nodiscard]] bool is_clean_record() const noexcept { return clean_record_; }
    [[nodiscard]] bool is_search_focused() const noexcept { return search_focused_; }
    [[nodiscard]] bool should_draw() const;

    void push_toast(std::string title, std::string body, ToastSeverity sev = ToastSeverity::Info);
    void update_telemetry(const TelemetrySnapshot& snap);

    void set_show_telemetry_bar(bool show) noexcept { show_telemetry_bar_ = show; }
    [[nodiscard]] bool show_telemetry_bar() const noexcept { return show_telemetry_bar_; }

    void set_show_new_badges(bool show) noexcept { show_new_badges_ = show; }
    [[nodiscard]] bool show_new_badges() const noexcept { return show_new_badges_; }

    void set_ui_sounds(bool on) noexcept { ui_sounds_ = on; }
    [[nodiscard]] bool ui_sounds() const noexcept { return ui_sounds_; }

    void draw(
        uint32_t screen_w, uint32_t screen_h,
        float scale, bool ultrawide_full_edge,
        ImFont* font_sans, ImFont* font_mono, ImFont* font_title = nullptr, ImFont* font_section = nullptr);

private:
    struct PageCursor {
        std::string page_id;
        int cursor = 0;
        int scroll_top = 0;
    };

    struct Toast {
        std::string title;
        std::string body;
        ToastSeverity sev = ToastSeverity::Info;
        uint64_t expires_at_ms = 0;
    };

    void process_navigation(const std::vector<FeatureItem>& visible_items);
    std::vector<FeatureItem> build_visible_items() const;
    std::string build_breadcrumbs() const;
    void adjust_slider(const FeatureItem& item, int direction);
    void activate_item(const FeatureItem& item);

    FeatureRegistry* registry_ = nullptr;
    input::InputManager* input_ = nullptr;

    bool open_ = true;
    bool clean_record_ = false;
    bool search_focused_ = false;
    bool remember_last_page_ = true;
    bool show_telemetry_bar_ = false;
    bool show_new_badges_ = true;
    bool ui_sounds_ = false;
    char search_buf_[128]{};

    std::vector<PageCursor> nav_stack_;
    int cursor_ = 0;
    int scroll_top_ = 0;
    float cursor_visual_y_ = 0.0f;
    bool cursor_visual_init_ = false;
    std::string last_drawn_page_;

    mutable std::mutex toast_mu_;
    std::deque<Toast> toasts_;

    mutable std::mutex tele_mu_;
    TelemetrySnapshot tele_{};
};

} // namespace nvi::render
