// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "render/linear_ui.hpp"
#include "render/theme.hpp"
#include "common/i18n.hpp"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace nvi::render {

namespace {
constexpr int kMaxVisibleRows = 11;

void play_subtle_cue(bool enabled) noexcept {
    if (!enabled) return;
    MessageBeep(0xFFFFFFFFu);
}

std::string ascii_upper(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') c -= ('a' - 'A');
    }
    return out;
}
} // namespace

void LinearUI::init(FeatureRegistry* registry, input::InputManager* input) {
    registry_ = registry;
    input_ = input;
    nav_stack_.clear();
    nav_stack_.push_back(PageCursor{"root", 0, 0});
    cursor_ = 0;
    scroll_top_ = 0;
}

void LinearUI::toggle_open() {
    set_open(!open_);
}

void LinearUI::set_open(bool open) {
    open_ = open;
    if (!open_) {
        search_focused_ = false;
        if (!remember_last_page_) {
            nav_stack_.clear();
            nav_stack_.push_back(PageCursor{"root", 0, 0});
            cursor_ = 0;
            scroll_top_ = 0;
        }
    }
}

void LinearUI::set_clean_record_mode(bool clean) {
    clean_record_ = clean;
    if (!clean_record_) {
        push_toast("OBS Clean Mode", i18n::tr("toast.clean_off"), ToastSeverity::Info);
    }
}

bool LinearUI::should_draw() const {
    if (clean_record_) return false;
    if (open_) return true;
    std::lock_guard lock(toast_mu_);
    const uint64_t now = GetTickCount64();
    for (const auto& t : toasts_) {
        if (now < t.expires_at_ms) return true;
    }
    return false;
}

void LinearUI::push_toast(std::string title, std::string body, ToastSeverity sev) {
    std::lock_guard lock(toast_mu_);
    if (toasts_.size() >= 4) {
        toasts_.pop_front();
    }
    toasts_.push_back(Toast{std::move(title), std::move(body), sev, GetTickCount64() + 3600});
}

void LinearUI::update_telemetry(const TelemetrySnapshot& snap) {
    std::lock_guard lock(tele_mu_);
    tele_ = snap;
}

std::vector<FeatureItem> LinearUI::build_visible_items() const {
    if (!registry_ || nav_stack_.empty()) return {};
    const std::string& pid = nav_stack_.back().page_id;
    if (pid == "search") {
        return registry_->search(search_buf_);
    }
    if (pid == "favourites") {
        return registry_->favourite_items();
    }
    return registry_->items_for_page(pid);
}

std::string LinearUI::build_breadcrumbs() const {
    std::string out;
    for (size_t i = 0; i < nav_stack_.size(); ++i) {
        if (i > 0) out += "  \xE2\x80\xBA  "; // › U+203A
        const std::string& pid = nav_stack_[i].page_id;
        if (pid == "root") out += i18n::tr("nav.root");
        else if (pid == "search") out += i18n::tr("nav.search");
        else if (pid == "favourites") out += i18n::tr("nav.favourites");
        else if (const auto* pg = registry_ ? registry_->find_page(pid) : nullptr) {
            out += i18n::tr(pg->title_key);
        } else {
            out += pid;
        }
    }
    return out;
}

void LinearUI::adjust_slider(const FeatureItem& item, int direction) {
    if (!registry_ || !item.getter || !item.setter) return;
    float val = item.getter();
    val += static_cast<float>(direction) * item.step_val;
    if (item.kind != FeatureKind::EnumCycle) {
        val = std::clamp(val, item.min_val, item.max_val);
    }
    registry_->set_value(item.id, val);
}

void LinearUI::activate_item(const FeatureItem& item) {
    if (!registry_) return;
    if (has_flag(item.flags, FeatureFlag::UnavailableInBuild)) {
        push_toast(i18n::tr("ui.unavailable"), i18n::tr(item.label_key), ToastSeverity::Warn);
        return;
    }
    if (item.kind == FeatureKind::Submenu) {
        if (!nav_stack_.empty()) {
            nav_stack_.back().cursor = cursor_;
            nav_stack_.back().scroll_top = scroll_top_;
        }
        nav_stack_.push_back(PageCursor{item.target_page_id, 0, 0});
        cursor_ = 0;
        scroll_top_ = 0;
        if (item.target_page_id == "search") {
            search_focused_ = true;
        }
    } else if (item.kind == FeatureKind::Toggle) {
        if (!has_flag(item.flags, FeatureFlag::ReadOnly)) {
            float cur = 0.0f;
            if (registry_->get_value(item.id, cur)) {
                registry_->set_value(item.id, cur > 0.5f ? 0.0f : 1.0f);
            } else if (item.getter && item.setter) {
                item.setter(item.getter() > 0.5f ? 0.0f : 1.0f);
            }
        }
    } else if (item.kind == FeatureKind::Action) {
        if (!registry_->invoke_action(item.id, 0) && item.action) {
            item.action(0);
        }
    } else if (item.kind == FeatureKind::EnumCycle) {
        adjust_slider(item, 1);
    }
}

void LinearUI::process_navigation(const std::vector<FeatureItem>& visible_items) {
    if (!input_) return;
    const auto events = input_->drain_nav_events();
    const int count = static_cast<int>(visible_items.size());
    if (count > 0) {
        cursor_ = std::clamp(cursor_, 0, count - 1);
    } else {
        cursor_ = 0;
    }

    const int max_rows = 11; // logical scroll cap updated per viewport in draw() if compact
    for (const auto ev : events) {
        if (ev != input::NavEvent::None) {
            play_subtle_cue(ui_sounds_);
        }
        switch (ev) {
            case input::NavEvent::Up:
                search_focused_ = false;
                if (count > 0) {
                    cursor_ = (cursor_ - 1 + count) % count;
                }
                break;
            case input::NavEvent::Down:
                search_focused_ = false;
                if (count > 0) {
                    cursor_ = (cursor_ + 1) % count;
                }
                break;
            case input::NavEvent::PageUp:
                search_focused_ = false;
                if (count > 0) {
                    cursor_ = std::max(0, cursor_ - 10);
                }
                break;
            case input::NavEvent::PageDown:
                search_focused_ = false;
                if (count > 0) {
                    cursor_ = std::min(count - 1, cursor_ + 10);
                }
                break;
            case input::NavEvent::Left:
                if (count > 0) {
                    const auto& it = visible_items[static_cast<size_t>(cursor_)];
                    if (it.kind == FeatureKind::FloatSlider || it.kind == FeatureKind::IntSlider || it.kind == FeatureKind::EnumCycle) {
                        adjust_slider(it, -1);
                    }
                }
                break;
            case input::NavEvent::Right:
                if (count > 0) {
                    const auto& it = visible_items[static_cast<size_t>(cursor_)];
                    if (it.kind == FeatureKind::FloatSlider || it.kind == FeatureKind::IntSlider || it.kind == FeatureKind::EnumCycle) {
                        adjust_slider(it, 1);
                    }
                }
                break;
            case input::NavEvent::Select:
                search_focused_ = false;
                if (count > 0) {
                    activate_item(visible_items[static_cast<size_t>(cursor_)]);
                }
                break;
            case input::NavEvent::Back:
                if (search_focused_) {
                    search_focused_ = false;
                } else if (nav_stack_.size() > 1) {
                    nav_stack_.pop_back();
                    cursor_ = nav_stack_.back().cursor;
                    scroll_top_ = nav_stack_.back().scroll_top;
                } else {
                    set_open(false);
                }
                break;
            case input::NavEvent::Favourite:
                if (count > 0 && registry_) {
                    const auto& it = visible_items[static_cast<size_t>(cursor_)];
                    if (it.kind != FeatureKind::Submenu) {
                        const bool added = registry_->toggle_favourite(it.id);
                        push_toast(
                            i18n::tr("nav.favourites"),
                            std::string(i18n::tr(it.label_key)) + (added ? " [+]" : " [-]"),
                            ToastSeverity::Info);
                    }
                }
                break;
            case input::NavEvent::SearchFocus:
                if (!nav_stack_.empty() && nav_stack_.back().page_id != "search") {
                    nav_stack_.back().cursor = cursor_;
                    nav_stack_.back().scroll_top = scroll_top_;
                    nav_stack_.push_back(PageCursor{"search", 0, 0});
                    cursor_ = 0;
                    scroll_top_ = 0;
                }
                search_focused_ = true;
                break;
            default:
                break;
        }
    }

    if (count > 0) {
        cursor_ = std::clamp(cursor_, 0, count - 1);
        if (cursor_ < scroll_top_) scroll_top_ = cursor_;
        if (cursor_ >= scroll_top_ + kMaxVisibleRows) scroll_top_ = cursor_ - kMaxVisibleRows + 1;
        scroll_top_ = std::clamp(scroll_top_, 0, std::max(0, count - kMaxVisibleRows));
    } else {
        scroll_top_ = 0;
    }
}

void LinearUI::draw(
    uint32_t screen_w, uint32_t screen_h,
    float scale, bool ultrawide_full_edge,
    ImFont* font_sans, ImFont* font_mono, ImFont* font_title, ImFont* font_section) {
    if (clean_record_) return;

    const float sw = static_cast<float>(screen_w);
    const float sh = static_cast<float>(screen_h);
    const float dpi = std::clamp(sh / 1080.0f, 0.92f, 2.0f) * std::clamp(scale, 0.80f, 1.50f);
    const int vis_cap = (sh < 780.0f) ? 9 : kMaxVisibleRows;

    // 16:9 Safe Edge vs Full Screen Edge on 21:9 / 32:9 ultrawide monitors
    float safe_left = std::floor(24.0f * dpi);
    float safe_right = std::floor(sw - 24.0f * dpi);
    if (!ultrawide_full_edge && sw / std::max(sh, 1.0f) > 1.85f) {
        const float w16_9 = sh * (16.0f / 9.0f);
        const float gutter = (sw - w16_9) * 0.5f;
        safe_left = std::floor(gutter + 24.0f * dpi);
        safe_right = std::floor(sw - gutter - 24.0f * dpi);
    }

    ImDrawList* bg = ImGui::GetForegroundDrawList();
    ImFont* sans = font_sans ? font_sans : ImGui::GetFont();
    ImFont* mono = font_mono ? font_mono : sans;
    ImFont* title_f = font_title ? font_title : sans;
    ImFont* sec_f = font_section ? font_section : title_f;
    auto snap = [](float x, float y) noexcept { return ImVec2(std::floor(x), std::floor(y)); };

    const ThemePalette pal = ThemeManager::palette();
    const ImU32 COL_BG_BACKDROP   = pal.bg_backdrop;
    const ImU32 COL_BG_PANEL      = pal.bg_panel;
    const ImU32 COL_BG_HEADER     = pal.bg_header;
    const ImU32 COL_BG_ROW_SEL    = pal.bg_row_sel;
    const ImU32 COL_BG_ROW_ALT    = pal.bg_row_alt;
    const ImU32 COL_BORDER_CRISP  = pal.border_crisp;
    const ImU32 COL_BORDER_ACTIVE = pal.border_active;
    const ImU32 COL_TEXT_PRIMARY  = pal.text_primary;
    const ImU32 COL_TEXT_SEC      = pal.text_secondary;
    const ImU32 COL_TEXT_MUTED    = pal.text_muted;
    const ImU32 COL_ACCENT        = pal.accent_primary;
    const ImU32 COL_GREEN         = pal.accent_success;
    const ImU32 COL_WARN          = pal.accent_warn;
    const ImU32 COL_ERR           = pal.accent_danger;

    const float sz_brand   = std::floor(title_f->FontSize > 1.0f ? title_f->FontSize : 25.0f * dpi);
    const float sz_section = std::floor(sec_f->FontSize > 1.0f ? sec_f->FontSize : 19.0f * dpi);
    const float sz_row     = std::floor(sans->FontSize > 1.0f ? sans->FontSize : 16.0f * dpi);
    const float sz_mono    = std::floor(mono->FontSize > 1.0f ? mono->FontSize : 14.0f * dpi);
    const float sz_crumb   = std::floor(13.0f * dpi);
    const float sz_desc    = std::floor(14.0f * dpi);
    const float sz_foot    = std::floor(12.5f * dpi);

    TelemetrySnapshot tele{};
    {
        std::lock_guard lock(tele_mu_);
        tele = tele_;
    }

    if (open_) {
        const auto items = build_visible_items();
        process_navigation(items);
        if (static_cast<int>(items.size()) > 0 && cursor_ >= scroll_top_ + vis_cap) {
            scroll_top_ = std::max(0, cursor_ - vis_cap + 1);
        }
        const auto refreshed = build_visible_items();
        const int total_items = static_cast<int>(refreshed.size());
        const int shown_rows = std::min(vis_cap, std::max(1, total_items));
        const bool is_root = (nav_stack_.size() == 1 && nav_stack_.back().page_id == "root");
        const bool is_search = (!nav_stack_.empty() && nav_stack_.back().page_id == "search");

        const float panel_w = std::floor(456.0f * dpi);
        const float px = safe_left;
        const float py = std::floor(24.0f * dpi);
        const float row_h = std::floor(34.0f * dpi);
        const float header_h = std::floor(46.0f * dpi);
        const float section_h = std::floor(34.0f * dpi);
        const float crumb_h = is_root ? 0.0f : std::floor(24.0f * dpi);
        const float search_h = is_search ? std::floor(36.0f * dpi) : 0.0f;
        const float list_pad_v = std::floor(6.0f * dpi);
        const float list_h = static_cast<float>(shown_rows) * row_h + list_pad_v * 2.0f;
        const float desc_h = std::floor(52.0f * dpi);
        const float footer_h = std::floor(46.0f * dpi);
        const float total_h = header_h + section_h + crumb_h + search_h + list_h + desc_h + footer_h;

        // Outer Linear.app container shell (#08090D, sharp 1px #23252A frame)
        bg->AddRectFilled(ImVec2(px, py), ImVec2(px + panel_w, py + total_h), COL_BG_BACKDROP, 3.0f);
        bg->AddRect(ImVec2(px, py), ImVec2(px + panel_w, py + total_h), COL_BORDER_CRISP, 3.0f, 0, 1.0f);

        // 1. Clean Top Header (NativeVI + subtle version badge, zero duplicate labels or SIM-tag bloat)
        bg->AddRectFilled(ImVec2(px + 1, py + 1), ImVec2(px + panel_w - 1, py + header_h), COL_BG_HEADER, 2.0f);
        bg->AddLine(ImVec2(px, py + header_h), ImVec2(px + panel_w, py + header_h), COL_BORDER_CRISP, 1.0f);
        bg->AddRectFilled(ImVec2(px + 14.0f * dpi, py + 12.0f * dpi),
                          ImVec2(px + 17.5f * dpi, py + header_h - 12.0f * dpi), COL_ACCENT, 1.0f);
        bg->AddText(title_f, sz_brand, snap(px + 26.0f * dpi, py + (header_h - sz_brand) * 0.5f),
                    COL_TEXT_PRIMARY, "NATIVE VI");

        if (tele.online_blocked) {
            const char* warn_lbl = "ONLINE BLOCKED";
            const ImVec2 ws = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, warn_lbl);
            bg->AddText(mono, sz_mono, snap(px + panel_w - ws.x - 14.0f * dpi, py + (header_h - sz_mono) * 0.5f),
                        COL_ERR, warn_lbl);
        } else {
            const char* ver_lbl = "v0.2";
            const ImVec2 vs = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, ver_lbl);
            bg->AddText(mono, sz_mono, snap(px + panel_w - vs.x - 14.0f * dpi, py + (header_h - sz_mono) * 0.5f),
                        COL_TEXT_MUTED, ver_lbl);
        }

        // 2. Section Bar ("MAIN MENU  1 / 11" or active submenu title + "X / Y")
        float cur_y = py + header_h;
        bg->AddRectFilled(ImVec2(px + 1, cur_y), ImVec2(px + panel_w - 1, cur_y + section_h), COL_BG_PANEL);
        bg->AddLine(ImVec2(px, cur_y + section_h), ImVec2(px + panel_w, cur_y + section_h), COL_BORDER_CRISP, 1.0f);

        std::string section_title;
        if (is_root) {
            section_title = ascii_upper(i18n::tr("nav.root"));
        } else if (is_search) {
            section_title = ascii_upper(i18n::tr("nav.search"));
        } else if (nav_stack_.back().page_id == "favourites") {
            section_title = ascii_upper(i18n::tr("nav.favourites"));
        } else if (const auto* pg = registry_ ? registry_->find_page(nav_stack_.back().page_id) : nullptr) {
            section_title = ascii_upper(i18n::tr(pg->title_key));
        } else {
            section_title = ascii_upper(nav_stack_.back().page_id);
        }

        bg->PushClipRect(ImVec2(px + 14.0f * dpi, cur_y), ImVec2(px + panel_w - 86.0f * dpi, cur_y + section_h), true);
        bg->AddText(sec_f, sz_section, snap(px + 14.0f * dpi, cur_y + (section_h - sz_section) * 0.5f),
                    COL_TEXT_PRIMARY, section_title.c_str());
        bg->PopClipRect();

        char count_str[32]{};
        std::snprintf(count_str, sizeof(count_str), "%d / %d", total_items > 0 ? (cursor_ + 1) : 0, total_items);
        const ImVec2 cs = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, count_str);
        bg->AddText(mono, sz_mono, snap(px + panel_w - cs.x - 14.0f * dpi, cur_y + (section_h - sz_mono) * 0.5f),
                    COL_TEXT_SEC, count_str);
        cur_y += section_h;

        // 3. Breadcrumb strip (shown only inside submenus)
        if (crumb_h > 0.0f) {
            bg->AddRectFilled(ImVec2(px + 1, cur_y), ImVec2(px + panel_w - 1, cur_y + crumb_h), COL_BG_HEADER);
            bg->AddLine(ImVec2(px, cur_y + crumb_h), ImVec2(px + panel_w, cur_y + crumb_h), COL_BORDER_CRISP, 1.0f);
            const std::string crumbs = build_breadcrumbs();
            bg->PushClipRect(ImVec2(px + 14.0f * dpi, cur_y), ImVec2(px + panel_w - 14.0f * dpi, cur_y + crumb_h), true);
            bg->AddText(sans, sz_crumb, snap(px + 14.0f * dpi, cur_y + (crumb_h - sz_crumb) * 0.5f),
                        COL_TEXT_MUTED, crumbs.c_str());
            bg->PopClipRect();
            cur_y += crumb_h;
        }

        // 4. Optional Search Input Row (opened via Ctrl+F or Settings -> Search)
        if (search_h > 0.0f) {
            bg->AddRectFilled(ImVec2(px + 1, cur_y), ImVec2(px + panel_w - 1, cur_y + search_h), COL_BG_HEADER);
            bg->AddLine(ImVec2(px, cur_y + search_h), ImVec2(px + panel_w, cur_y + search_h), COL_BORDER_CRISP, 1.0f);

            ImGui::SetNextWindowPos(ImVec2(px + 10.0f * dpi, cur_y + 4.0f * dpi));
            ImGui::SetNextWindowSize(ImVec2(panel_w - 20.0f * dpi, search_h - 8.0f * dpi));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.07f, 0.075f, 0.09f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.23f, 0.24f, 0.28f, 1.0f));
            ImGui::Begin("##nvi_search_box", nullptr,
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
            if (search_focused_) {
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##q", i18n::tr("ui.search_hint"), search_buf_, sizeof(search_buf_));
            if (ImGui::IsItemActive()) {
                search_focused_ = true;
            }
            ImGui::End();
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar(3);
            cur_y += search_h;
        }

        // 5. Scrollable Item Rows
        const bool has_scrollbar = (total_items > vis_cap);
        const float content_right = px + panel_w - (has_scrollbar ? 18.0f : 14.0f) * dpi;
        const float row_y = cur_y + list_pad_v;
        const std::string active_page = nav_stack_.empty() ? std::string() : nav_stack_.back().page_id;

        if (total_items == 0) {
            cursor_visual_init_ = false;
            bg->AddText(sans, sz_row, ImVec2(px + 16.0f * dpi, row_y + 8.0f * dpi),
                        COL_TEXT_MUTED, i18n::tr("ui.empty_list"));
        } else {
            // Alternating subtle row stripes drawn first, then smooth interpolated selection bar
            for (int r = 0; r < shown_rows; ++r) {
                const int idx = scroll_top_ + r;
                if (idx >= total_items) break;
                const float ry0 = row_y + static_cast<float>(r) * row_h;
                const float ry1 = ry0 + row_h - 2.0f * dpi;
                if (r % 2 == 1) {
                    bg->AddRectFilled(ImVec2(px + 6.0f * dpi, ry0),
                                      ImVec2(px + panel_w - (has_scrollbar ? 12.0f : 6.0f) * dpi, ry1),
                                      COL_BG_ROW_ALT, 2.0f);
                }
            }

            const float target_y = row_y + static_cast<float>(std::clamp(cursor_ - scroll_top_, 0, shown_rows - 1)) * row_h;
            const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.1f);
            if (!cursor_visual_init_ || last_drawn_page_ != active_page) {
                cursor_visual_y_ = target_y;
                cursor_visual_init_ = true;
                last_drawn_page_ = active_page;
            } else {
                const float alpha = 1.0f - std::exp(-22.0f * dt);
                cursor_visual_y_ += (target_y - cursor_visual_y_) * alpha;
            }
            const float sel_y0 = std::clamp(cursor_visual_y_, row_y, row_y + static_cast<float>(std::max(0, shown_rows - 1)) * row_h);
            const float sel_y1 = sel_y0 + row_h - 2.0f * dpi;
            bg->AddRectFilled(ImVec2(px + 6.0f * dpi, sel_y0),
                              ImVec2(px + panel_w - (has_scrollbar ? 12.0f : 6.0f) * dpi, sel_y1),
                              COL_BG_ROW_SEL, 2.0f);
            bg->AddRect(ImVec2(px + 6.0f * dpi, sel_y0),
                        ImVec2(px + panel_w - (has_scrollbar ? 12.0f : 6.0f) * dpi, sel_y1),
                        COL_BORDER_ACTIVE, 2.0f, 0, 1.0f);
            bg->AddRectFilled(ImVec2(px + 6.0f * dpi, sel_y0 + 4.0f * dpi),
                              ImVec2(px + 8.5f * dpi, sel_y1 - 4.0f * dpi), COL_ACCENT, 1.0f);

            for (int r = 0; r < shown_rows; ++r) {
                const int idx = scroll_top_ + r;
                if (idx >= total_items) break;
                const FeatureItem& it = refreshed[static_cast<size_t>(idx)];
                const bool selected = (idx == cursor_);
                const float ry0 = row_y + static_cast<float>(r) * row_h;
                const float ry1 = ry0 + row_h - 2.0f * dpi;

                const bool unavailable = has_flag(it.flags, FeatureFlag::UnavailableInBuild);
                const bool experimental = has_flag(it.flags, FeatureFlag::Experimental);
                const bool is_new = show_new_badges_ && has_flag(it.flags, FeatureFlag::NewBadge);
                const ImU32 lbl_col = unavailable ? COL_TEXT_MUTED : (selected ? COL_TEXT_PRIMARY : COL_TEXT_SEC);
                const char* label = i18n::tr(it.label_key);
                const float lbl_x = std::floor(px + 16.0f * dpi);
                const float lbl_y = std::floor((ry0 + ry1 - sz_row) * 0.5f);
                const ImVec2 lsz = sans->CalcTextSizeA(sz_row, FLT_MAX, 0.0f, label);

                // Reserve space on the right for the control widget before clipping label
                const float ctrl_reserve = (it.kind == FeatureKind::Submenu) ? 28.0f * dpi
                                         : (it.kind == FeatureKind::Toggle) ? 48.0f * dpi : 108.0f * dpi;
                const float lbl_max_x = content_right - ctrl_reserve;

                bg->PushClipRect(ImVec2(lbl_x, ry0), ImVec2(std::max(lbl_x + 20.0f, lbl_max_x), ry1), true);
                bg->AddText(sans, sz_row, ImVec2(lbl_x, lbl_y), lbl_col, label);
                bg->PopClipRect();

                // Active module / bookmarked indicator dot & optional NEW badge
                const bool show_dot =
                    (it.kind == FeatureKind::Submenu && registry_ && registry_->page_has_active_toggle(it.target_page_id)) ||
                    (it.kind != FeatureKind::Submenu && registry_ && registry_->is_favourite(it.id));
                float badge_x = std::floor(lbl_x + lsz.x + 10.0f * dpi);
                if (show_dot && badge_x < lbl_max_x - 4.0f * dpi) {
                    bg->AddCircleFilled(ImVec2(badge_x, std::floor((ry0 + ry1) * 0.5f)), 3.0f * dpi, COL_ACCENT);
                    badge_x = std::floor(badge_x + 10.0f * dpi);
                }
                if (is_new && badge_x + 32.0f * dpi < lbl_max_x) {
                    const float bw = std::floor(30.0f * dpi);
                    const float bh = std::floor(14.0f * dpi);
                    const float by = std::floor((ry0 + ry1 - bh) * 0.5f);
                    bg->AddRectFilled(ImVec2(badge_x, by), ImVec2(badge_x + bw, by + bh), COL_ACCENT, 2.0f);
                    const float n_sz = std::floor(10.0f * dpi);
                    const ImVec2 nsz = mono->CalcTextSizeA(n_sz, FLT_MAX, 0.0f, "NEW");
                    bg->AddText(mono, n_sz,
                                snap(badge_x + (bw - nsz.x) * 0.5f, by + (bh - nsz.y) * 0.5f),
                                COL_TEXT_PRIMARY, "NEW");
                }

                // Right-side widget
                if (unavailable) {
                    const char* badge = "[N/A]";
                    const ImVec2 bsz = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, badge);
                    bg->AddText(mono, sz_mono, snap(content_right - bsz.x, (ry0 + ry1 - sz_mono) * 0.5f), COL_ERR, badge);
                } else if (it.kind == FeatureKind::Submenu) {
                    const char* arrow = "\xE2\x80\xBA"; // ›
                    const float a_sz = std::floor(sz_row + 2.0f * dpi);
                    const ImVec2 asz = sans->CalcTextSizeA(a_sz, FLT_MAX, 0.0f, arrow);
                    bg->AddText(sans, a_sz,
                                snap(content_right - asz.x, (ry0 + ry1 - a_sz) * 0.5f - 1.0f * dpi),
                                selected ? COL_TEXT_PRIMARY : COL_TEXT_MUTED, arrow);
                } else if (it.kind == FeatureKind::Toggle) {
                    const bool on = it.getter ? (it.getter() > 0.5f) : false;
                    const float pill_w = 32.0f * dpi;
                    const float pill_h = 16.0f * dpi;
                    const float pill_x = content_right - pill_w;
                    const float pill_y = (ry0 + ry1 - pill_h) * 0.5f;
                    bg->AddRectFilled(ImVec2(pill_x, pill_y), ImVec2(pill_x + pill_w, pill_y + pill_h),
                                      on ? COL_ACCENT : COL_BG_HEADER, pill_h * 0.5f);
                    bg->AddRect(ImVec2(pill_x, pill_y), ImVec2(pill_x + pill_w, pill_y + pill_h),
                                on ? COL_ACCENT : COL_BORDER_ACTIVE, pill_h * 0.5f, 0, 1.0f);
                    const float knob_r = 5.5f * dpi;
                    const float knob_x = on ? (pill_x + pill_w - knob_r - 3.0f * dpi) : (pill_x + knob_r + 3.0f * dpi);
                    bg->AddCircleFilled(ImVec2(knob_x, pill_y + pill_h * 0.5f), knob_r, COL_TEXT_PRIMARY);
                } else if (it.kind == FeatureKind::FloatSlider || it.kind == FeatureKind::IntSlider || it.kind == FeatureKind::EnumCycle) {
                    const float val = it.getter ? it.getter() : it.min_val;
                    std::string val_str;
                    if (it.dynamic_label) {
                        val_str = it.dynamic_label();
                    } else if (it.kind == FeatureKind::IntSlider) {
                        char b[32]{};
                        std::snprintf(b, sizeof(b), it.value_fmt.empty() ? "%d" : it.value_fmt.c_str(),
                                      static_cast<int>(std::lround(val)));
                        val_str = b;
                    } else {
                        char b[32]{};
                        std::snprintf(b, sizeof(b), it.value_fmt.empty() ? "%.2f" : it.value_fmt.c_str(), val);
                        val_str = b;
                    }
                    const ImVec2 vsz = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, val_str.c_str());
                    const float vy = std::floor((ry0 + ry1 - sz_mono) * 0.5f);

                    if (it.kind == FeatureKind::EnumCycle) {
                        const char* chev_r = " \xE2\x80\xBA";
                        const char* chev_l = "\xE2\x80\xB9 ";
                        const ImVec2 crs = sans->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, chev_r);
                        const ImVec2 cls = sans->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, chev_l);
                        const float rx_chev = content_right - crs.x;
                        const float val_x = rx_chev - vsz.x;
                        const float lx_chev = val_x - cls.x;
                        bg->AddText(sans, sz_mono, snap(lx_chev, vy), selected ? COL_ACCENT : COL_TEXT_MUTED, chev_l);
                        bg->AddText(mono, sz_mono, snap(val_x, vy), selected ? COL_TEXT_PRIMARY : COL_TEXT_SEC, val_str.c_str());
                        bg->AddText(sans, sz_mono, snap(rx_chev, vy), selected ? COL_ACCENT : COL_TEXT_MUTED, chev_r);
                    } else {
                        bg->AddText(mono, sz_mono, snap(content_right - vsz.x, vy),
                                    selected ? COL_TEXT_PRIMARY : COL_TEXT_SEC, val_str.c_str());
                        if (it.max_val > it.min_val) {
                            const float track_w = 54.0f * dpi;
                            const float track_h = 4.0f * dpi;
                            const float track_x = content_right - vsz.x - 10.0f * dpi - track_w;
                            const float track_y = std::floor((ry0 + ry1 - track_h) * 0.5f);
                            const float t = std::clamp((val - it.min_val) / (it.max_val - it.min_val), 0.0f, 1.0f);
                            bg->AddRectFilled(ImVec2(track_x, track_y), ImVec2(track_x + track_w, track_y + track_h),
                                              COL_BORDER_CRISP, 2.0f);
                            bg->AddRectFilled(ImVec2(track_x, track_y), ImVec2(track_x + track_w * t, track_y + track_h),
                                              COL_ACCENT, 2.0f);
                        }
                    }
                } else if (it.kind == FeatureKind::Action) {
                    if (it.dynamic_label) {
                        const std::string dl = it.dynamic_label();
                        const ImVec2 dsz = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, dl.c_str());
                        bg->AddText(mono, sz_mono, snap(content_right - dsz.x, (ry0 + ry1 - sz_mono) * 0.5f),
                                    COL_ACCENT, dl.c_str());
                    } else if (experimental) {
                        const char* exp = "EXP";
                        const ImVec2 esz = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, exp);
                        bg->AddText(mono, sz_mono, snap(content_right - esz.x, (ry0 + ry1 - sz_mono) * 0.5f),
                                    COL_WARN, exp);
                    }
                }
            }

            // Right scrollbar thumb when list overflows visible rows
            if (has_scrollbar) {
                const float sb_x0 = px + panel_w - 8.0f * dpi;
                const float sb_x1 = px + panel_w - 5.0f * dpi;
                const float sb_y0 = row_y + 2.0f * dpi;
                const float sb_y1 = cur_y + list_h - list_pad_v - 2.0f * dpi;
                const float track_h = std::max(10.0f, sb_y1 - sb_y0);
                bg->AddRectFilled(ImVec2(sb_x0, sb_y0), ImVec2(sb_x1, sb_y1), COL_BORDER_CRISP, 1.5f);
                const float thumb_frac = static_cast<float>(shown_rows) / static_cast<float>(total_items);
                const float thumb_h = std::max(16.0f * dpi, track_h * thumb_frac);
                const float max_scroll = static_cast<float>(std::max(1, total_items - shown_rows));
                const float thumb_y = sb_y0 + (track_h - thumb_h) * (static_cast<float>(scroll_top_) / max_scroll);
                bg->AddRectFilled(ImVec2(sb_x0, thumb_y), ImVec2(sb_x1, thumb_y + thumb_h), COL_ACCENT, 1.5f);
            }
        }
        cur_y += list_h;

        // 6. Description Callout (crisp left slate-indigo accent bar, clipped 2 lines)
        bg->AddRectFilled(ImVec2(px + 1, cur_y), ImVec2(px + panel_w - 1, cur_y + desc_h), COL_BG_HEADER);
        bg->AddLine(ImVec2(px, cur_y), ImVec2(px + panel_w, cur_y), COL_BORDER_CRISP, 1.0f);
        bg->AddRectFilled(ImVec2(px + 10.0f * dpi, cur_y + 8.0f * dpi),
                          ImVec2(px + 12.5f * dpi, cur_y + desc_h - 8.0f * dpi), COL_ACCENT, 1.0f);
        if (total_items > 0) {
            const FeatureItem& sel = refreshed[static_cast<size_t>(cursor_)];
            const char* desc = i18n::tr(sel.desc_key);
            bg->PushClipRect(ImVec2(px + 18.0f * dpi, cur_y + 5.0f * dpi),
                             ImVec2(px + panel_w - 12.0f * dpi, cur_y + desc_h - 5.0f * dpi), true);
            bg->AddText(sans, sz_desc, snap(px + 20.0f * dpi, cur_y + 7.0f * dpi),
                        COL_TEXT_SEC, desc, nullptr, panel_w - 34.0f * dpi);
            bg->PopClipRect();
        }
        cur_y += desc_h;

        // 7. Crisp 2-line Footer (shows active menu toggle key dynamically, respects gamepad vs keyboard)
        bg->AddLine(ImVec2(px, cur_y), ImVec2(px + panel_w, cur_y), COL_BORDER_CRISP, 1.0f);
        const bool gp_mode = input_ && input_->last_input_was_gamepad();
        const bool capturing = input_ && input_->is_capturing();
        bool can_adjust = false;
        if (total_items > 0) {
            const auto k = refreshed[static_cast<size_t>(cursor_)].kind;
            can_adjust = (k == FeatureKind::FloatSlider || k == FeatureKind::IntSlider || k == FeatureKind::EnumCycle);
        }

        if (capturing) {
            bg->AddText(mono, sz_foot, snap(px + 14.0f * dpi, cur_y + 15.0f * dpi),
                        COL_ACCENT, i18n::tr("ui.capture_key_hint"));
        } else {
            const float f_y1 = std::floor(cur_y + 8.0f * dpi);
            const float f_y2 = std::floor(cur_y + 25.0f * dpi);
            if (gp_mode) {
                bg->AddText(sans, sz_foot, snap(px + 14.0f * dpi, f_y1), COL_TEXT_SEC, "D-Pad: Navigate");
                const char* adj = "LB/RB: Page   L/R: Adjust";
                const ImVec2 asz = sans->CalcTextSizeA(sz_foot, FLT_MAX, 0.0f, adj);
                bg->AddText(sans, sz_foot, snap(px + panel_w - asz.x - 14.0f * dpi, f_y1),
                            can_adjust ? COL_TEXT_SEC : COL_TEXT_MUTED, adj);

                bg->AddText(sans, sz_foot, snap(px + 14.0f * dpi, f_y2), COL_TEXT_SEC, "A: Select");
                const char* b_str = "B: Back";
                const ImVec2 bsz = sans->CalcTextSizeA(sz_foot, FLT_MAX, 0.0f, b_str);
                bg->AddText(sans, sz_foot, snap(px + (panel_w - bsz.x) * 0.5f, f_y2), COL_TEXT_SEC, b_str);
                const char* c_str = "RB+Right: Close";
                const ImVec2 csz = sans->CalcTextSizeA(sz_foot, FLT_MAX, 0.0f, c_str);
                bg->AddText(sans, sz_foot, snap(px + panel_w - csz.x - 14.0f * dpi, f_y2), COL_TEXT_SEC, c_str);
            } else {
                const std::string menu_key = input_
                    ? input::InputManager::vk_name(input_->get_vk(input::BindAction::ToggleMenu))
                    : "F4";
                const std::string close_lbl = menu_key + ": Close";

                bg->AddText(sans, sz_foot, snap(px + 14.0f * dpi, f_y1), COL_TEXT_SEC, "Up/Down: Navigate");
                const char* adj = "Left/Right: Adjust";
                const ImVec2 asz = sans->CalcTextSizeA(sz_foot, FLT_MAX, 0.0f, adj);
                bg->AddText(sans, sz_foot, snap(px + panel_w - asz.x - 14.0f * dpi, f_y1),
                            can_adjust ? COL_TEXT_SEC : COL_TEXT_MUTED, adj);

                bg->AddText(sans, sz_foot, snap(px + 14.0f * dpi, f_y2), COL_TEXT_SEC, "Enter: Select");
                const char* b_str = "Backspace / -: Back";
                const ImVec2 bsz = sans->CalcTextSizeA(sz_foot, FLT_MAX, 0.0f, b_str);
                bg->AddText(sans, sz_foot, snap(px + (panel_w - bsz.x) * 0.5f, f_y2), COL_TEXT_SEC, b_str);
                const ImVec2 csz = sans->CalcTextSizeA(sz_foot, FLT_MAX, 0.0f, close_lbl.c_str());
                bg->AddText(sans, sz_foot, snap(px + panel_w - csz.x - 14.0f * dpi, f_y2),
                            COL_TEXT_SEC, close_lbl.c_str());
            }
        }
    }

    // Telemetry HUD Corner Pill (only when explicitly enabled in Settings, never cluttering the menu box)
    if (show_telemetry_bar_) {
        char hud_line[128]{};
        std::snprintf(hud_line, sizeof(hud_line), "XYZ %.1f %.1f %.1f  |  %02d:%02d  |  HP %d",
                      tele.x, tele.y, tele.z, tele.clock_hour, tele.clock_minute, tele.health);
        const ImVec2 hsz = mono->CalcTextSizeA(sz_mono, FLT_MAX, 0.0f, hud_line);
        const float hw = hsz.x + 20.0f * dpi;
        const float hh = 26.0f * dpi;
        const float hx = std::floor(safe_right - hw);
        const float hy = std::floor(24.0f * dpi);
        bg->AddRectFilled(ImVec2(hx, hy), ImVec2(hx + hw, hy + hh), COL_BG_BACKDROP, 3.0f);
        bg->AddRect(ImVec2(hx, hy), ImVec2(hx + hw, hy + hh), COL_BORDER_CRISP, 3.0f, 0, 1.0f);
        bg->AddText(mono, sz_mono, snap(hx + 10.0f * dpi, hy + (hh - sz_mono) * 0.5f), COL_TEXT_SEC, hud_line);
    }

    // Desktop Preview: Live Simulator Inspector Card on right side (immediate visual feedback without launching GTA6)
    if (tele.host_tag == "Preview" && sw >= 1000.0f && !tele.cursor_inspector) {
        const float cw = std::floor(324.0f * dpi);
        const float ch = std::floor(228.0f * dpi);
        const float cx = safe_right - cw;
        const float cy = show_telemetry_bar_ ? std::floor(60.0f * dpi) : std::floor(24.0f * dpi);

        bg->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + cw, cy + ch), COL_BG_BACKDROP, 3.0f);
        bg->AddRect(ImVec2(cx, cy), ImVec2(cx + cw, cy + ch), COL_BORDER_CRISP, 3.0f, 0, 1.0f);
        bg->AddRectFilled(ImVec2(cx + 1, cy + 1), ImVec2(cx + cw - 1, cy + 32.0f * dpi), COL_BG_HEADER, 2.0f);
        bg->AddLine(ImVec2(cx, cy + 32.0f * dpi), ImVec2(cx + cw, cy + 32.0f * dpi), COL_BORDER_CRISP, 1.0f);
        bg->AddRectFilled(ImVec2(cx + 10.0f * dpi, cy + 9.0f * dpi),
                          ImVec2(cx + 13.0f * dpi, cy + 23.0f * dpi), COL_ACCENT, 1.0f);
        bg->AddText(sec_f, sz_section, snap(cx + 20.0f * dpi, cy + 7.0f * dpi), COL_TEXT_PRIMARY, "LIVE SIMULATOR");

        auto draw_kv = [&](float row_y_off, const char* k, const char* v, ImU32 vcol = 0) {
            const float ly = std::floor(cy + row_y_off * dpi);
            bg->AddText(sans, sz_crumb, snap(cx + 12.0f * dpi, ly), COL_TEXT_MUTED, k);
            const ImVec2 vsz = mono->CalcTextSizeA(sz_crumb, FLT_MAX, 0.0f, v);
            bg->AddText(mono, sz_crumb, snap(cx + cw - vsz.x - 12.0f * dpi, ly), vcol ? vcol : COL_TEXT_PRIMARY, v);
        };

        char b_xyz[64]{}, b_hp[48]{}, b_clk[48]{}, b_veh[48]{}, b_ent[64]{}, b_wld[48]{};
        std::snprintf(b_xyz, sizeof(b_xyz), "%.1f, %.1f, %.1f", tele.x, tele.y, tele.z);
        std::snprintf(b_hp, sizeof(b_hp), "%d / %d  (Arm %.0f)", tele.health, tele.max_health, tele.total_armour);
        std::snprintf(b_clk, sizeof(b_clk), "%02d:%02d  (%.2fx)", tele.clock_hour, tele.clock_minute, tele.time_scale);
        if (tele.in_vehicle) {
            const float shown = tele.speed_use_mph ? (tele.speed_kmh * 0.621371f) : tele.speed_kmh;
            std::snprintf(b_veh, sizeof(b_veh), "%.0f %s  (%u spawned)", shown, tele.speed_use_mph ? "MPH" : "KM/H", tele.spawned_vehs);
        } else {
            std::snprintf(b_veh, sizeof(b_veh), "On Foot  (%u spawned)", tele.spawned_vehs);
        }
        std::snprintf(b_ent, sizeof(b_ent), "%u Peds  |  %u Props", tele.spawned_peds, tele.spawned_props);
        std::snprintf(b_wld, sizeof(b_wld), "Water %+.0fm  |  Wanted %d*", tele.water_offset, tele.wanted_level);

        draw_kv(42.0f,  "Position",    b_xyz);
        draw_kv(64.0f,  "Vitals",      b_hp);
        draw_kv(86.0f,  "Clock",       b_clk);
        draw_kv(108.0f, "World",       b_wld);
        draw_kv(130.0f, "Vehicle",     b_veh);
        draw_kv(152.0f, "Spawned",     b_ent);
        draw_kv(174.0f, "Noclip",      tele.noclip_active ? "ACTIVE" : "OFF", tele.noclip_active ? COL_ACCENT : COL_TEXT_SEC);
        draw_kv(196.0f, "FreeCam",     tele.freecam_active ? "ACTIVE (F2)" : "OFF", tele.freecam_active ? COL_ACCENT : COL_TEXT_SEC);
    }

    // Toast stack (bottom-right inside safe bounds) & optional Speedometer pill
    float bottom_cursor_y = sh - 24.0f * dpi;
    if (tele.speedometer_on && tele.in_vehicle) {
        const float shown = tele.speed_use_mph ? (tele.speed_kmh * 0.621371f) : tele.speed_kmh;
        char spd_str[32]{};
        std::snprintf(spd_str, sizeof(spd_str), "%3.0f %s", shown, tele.speed_use_mph ? "MPH" : "KM/H");
        const float sw_box = 128.0f * dpi;
        const float sh_box = 36.0f * dpi;
        const float sx = safe_right - sw_box;
        bottom_cursor_y -= sh_box;
        bg->AddRectFilled(ImVec2(sx, bottom_cursor_y), ImVec2(sx + sw_box, bottom_cursor_y + sh_box), COL_BG_BACKDROP, 3.0f);
        bg->AddRect(ImVec2(sx, bottom_cursor_y), ImVec2(sx + sw_box, bottom_cursor_y + sh_box), COL_BORDER_ACTIVE, 3.0f, 0, 1.0f);
        bg->AddRectFilled(ImVec2(sx, bottom_cursor_y + 6.0f * dpi), ImVec2(sx + 3.0f * dpi, bottom_cursor_y + sh_box - 6.0f * dpi), COL_ACCENT, 1.0f);
        const ImVec2 ssz = mono->CalcTextSizeA(sz_section, FLT_MAX, 0.0f, spd_str);
        bg->AddText(mono, sz_section, snap(sx + (sw_box - ssz.x) * 0.5f, bottom_cursor_y + (sh_box - sz_section) * 0.5f),
                    COL_TEXT_PRIMARY, spd_str);
        bottom_cursor_y -= 10.0f * dpi;
    }

    {
        std::lock_guard lock(toast_mu_);
        const uint64_t now = GetTickCount64();
        while (!toasts_.empty() && now >= toasts_.front().expires_at_ms) {
            toasts_.pop_front();
        }
        float ty = bottom_cursor_y;
        for (auto it = toasts_.rbegin(); it != toasts_.rend(); ++it) {
            const ImVec2 tsz = sans->CalcTextSizeA(sz_row, FLT_MAX, 0.0f, it->title.c_str());
            const ImVec2 bsz = sans->CalcTextSizeA(sz_desc, FLT_MAX, 0.0f, it->body.c_str());
            const float needed_w = std::max(tsz.x + 38.0f * dpi, bsz.x + 28.0f * dpi);
            const float max_tw = std::max(320.0f * dpi, std::min(520.0f * dpi, (safe_right - safe_left) * 0.45f));
            const float tw = std::floor(std::clamp(needed_w, 320.0f * dpi, max_tw));
            const float th = std::floor(52.0f * dpi);
            const float tx = std::floor(safe_right - tw);
            ty = std::floor(ty - th);
            bg->AddRectFilled(ImVec2(tx, ty), ImVec2(tx + tw, ty + th), COL_BG_BACKDROP, 3.0f);
            bg->AddRect(ImVec2(tx, ty), ImVec2(tx + tw, ty + th), COL_BORDER_ACTIVE, 3.0f, 0, 1.0f);
            const ImU32 dot_col = (it->sev == ToastSeverity::Error) ? COL_ERR
                                : (it->sev == ToastSeverity::Warn)  ? COL_WARN
                                : (it->sev == ToastSeverity::Success) ? COL_GREEN : COL_ACCENT;
            bg->AddCircleFilled(ImVec2(tx + 14.0f * dpi, ty + 16.0f * dpi), 3.5f * dpi, dot_col);
            bg->PushClipRect(ImVec2(tx + 8.0f * dpi, ty), ImVec2(tx + tw - 8.0f * dpi, ty + th), true);
            bg->AddText(sans, sz_row, snap(tx + 24.0f * dpi, ty + 7.0f * dpi), COL_TEXT_PRIMARY, it->title.c_str());
            bg->AddText(sans, sz_desc, snap(tx + 14.0f * dpi, ty + 27.0f * dpi), COL_TEXT_SEC, it->body.c_str());
            bg->PopClipRect();
            ty -= 8.0f * dpi;
        }
    }
}

} // namespace nvi::render
