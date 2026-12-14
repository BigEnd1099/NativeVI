// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nvi {

enum class FeatureKind : uint8_t {
    Toggle = 0,
    FloatSlider = 1,
    IntSlider = 2,
    Action = 3,
    Submenu = 4,
    EnumCycle = 5
};

enum class FeatureFlag : uint32_t {
    None = 0,
    Experimental = 1u << 0,
    UnavailableInBuild = 1u << 1,
    ReadOnly = 1u << 2,
    Persistable = 1u << 3,
    NewBadge = 1u << 4
};

inline FeatureFlag operator|(FeatureFlag a, FeatureFlag b) noexcept {
    return static_cast<FeatureFlag>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}
inline bool has_flag(FeatureFlag mask, FeatureFlag f) noexcept {
    return (static_cast<uint32_t>(mask) & static_cast<uint32_t>(f)) != 0;
}

struct FeatureItem {
    std::string id;             // e.g. "player.god_mode"
    std::string page_id;        // e.g. "player", "world", "settings"
    std::string label_key;      // i18n key
    std::string desc_key;       // i18n key
    FeatureKind kind = FeatureKind::Action;
    FeatureFlag flags = FeatureFlag::None;

    float min_val = 0.0f;
    float max_val = 1.0f;
    float step_val = 1.0f;
    std::string value_fmt;      // e.g. "%.2fx", "%d", "%.0f nits"

    // Callbacks executed/queried on appropriate threads via queue or atomic state
    std::function<float()> getter;
    std::function<void(float)> setter;
    std::function<void(uint64_t)> action;
    std::function<std::string()> dynamic_label; // optional override (e.g., enum text or live value)
    std::string target_page_id; // for Submenu
};

struct PageDef {
    std::string id;
    std::string parent_id;
    std::string title_key;
};

class FeatureRegistry {
public:
    void clear();
    void register_page(PageDef page);
    void register_item(FeatureItem item);
    using DynamicPageFn = std::function<std::vector<FeatureItem>()>;
    using SearchProviderFn = std::function<void(std::string_view lower_query, std::vector<FeatureItem>& out, size_t max_add)>;
    void register_dynamic_page(std::string page_id, DynamicPageFn provider);
    void register_search_provider(std::string id, SearchProviderFn fn);

    [[nodiscard]] const PageDef* find_page(std::string_view page_id) const;
    [[nodiscard]] std::vector<FeatureItem> items_for_page(std::string_view page_id) const;
    [[nodiscard]] std::vector<FeatureItem> search(std::string_view query_utf8) const;
    [[nodiscard]] std::vector<FeatureItem> favourite_items() const;
    [[nodiscard]] const FeatureItem* find_item(std::string_view id) const;

    bool set_value(std::string_view id, float val);
    bool get_value(std::string_view id, float& out_val) const;
    bool invoke_action(std::string_view id, uint64_t arg = 0);

    bool is_favourite(std::string_view id) const;
    bool toggle_favourite(std::string_view id);
    void move_favourite(std::string_view id, int delta);
    void clear_favourites();
    void load_favourites();
    void save_favourites() const;

    void load_persisted_state(const std::filesystem::path& file_override = {});
    void save_persisted_state(const std::filesystem::path& file_override = {}) const;

    void set_item_unavailable(std::string_view id, bool unavailable);
    [[nodiscard]] bool page_has_active_toggle(std::string_view page_id, int depth = 0) const;
    void turn_everything_off();
    [[nodiscard]] std::string export_capabilities_json(bool online_blocked) const;

private:
    mutable std::mutex mu_;
    std::vector<PageDef> pages_;
    std::vector<FeatureItem> items_;
    std::unordered_map<std::string, size_t> item_index_;
    std::unordered_map<std::string, DynamicPageFn> dynamic_pages_;
    std::vector<std::pair<std::string, SearchProviderFn>> search_providers_;
    std::vector<std::string> favourites_;
};

} // namespace nvi
