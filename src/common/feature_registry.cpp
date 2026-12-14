// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/feature_registry.hpp"
#include "common/i18n.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include <algorithm>
#include <cctype>

namespace nvi {

namespace {
std::string to_lower_ascii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c += ('a' - 'A');
    }
    return out;
}
} // namespace

void FeatureRegistry::clear() {
    std::lock_guard lock(mu_);
    pages_.clear();
    items_.clear();
    item_index_.clear();
    dynamic_pages_.clear();
    search_providers_.clear();
}

void FeatureRegistry::register_dynamic_page(std::string page_id, DynamicPageFn provider) {
    std::lock_guard lock(mu_);
    dynamic_pages_[std::move(page_id)] = std::move(provider);
}

void FeatureRegistry::register_search_provider(std::string id, SearchProviderFn fn) {
    std::lock_guard lock(mu_);
    for (auto& kv : search_providers_) {
        if (kv.first == id) {
            kv.second = std::move(fn);
            return;
        }
    }
    search_providers_.emplace_back(std::move(id), std::move(fn));
}

void FeatureRegistry::register_page(PageDef page) {
    std::lock_guard lock(mu_);
    for (auto& p : pages_) {
        if (p.id == page.id) {
            p = std::move(page);
            return;
        }
    }
    pages_.push_back(std::move(page));
}

void FeatureRegistry::register_item(FeatureItem item) {
    std::lock_guard lock(mu_);
    auto it = item_index_.find(item.id);
    if (it != item_index_.end() && it->second < items_.size()) {
        items_[it->second] = std::move(item);
        return;
    }
    item_index_.emplace(item.id, items_.size());
    items_.push_back(std::move(item));
}

const PageDef* FeatureRegistry::find_page(std::string_view page_id) const {
    std::lock_guard lock(mu_);
    for (const auto& p : pages_) {
        if (p.id == page_id) return &p;
    }
    return nullptr;
}

std::vector<FeatureItem> FeatureRegistry::items_for_page(std::string_view page_id) const {
    DynamicPageFn dyn;
    std::vector<FeatureItem> out;
    {
        std::lock_guard lock(mu_);
        for (const auto& it : items_) {
            if (it.page_id == page_id) out.push_back(it);
        }
        auto dit = dynamic_pages_.find(std::string(page_id));
        if (dit != dynamic_pages_.end()) {
            dyn = dit->second;
        }
    }
    if (dyn) {
        auto extra = dyn();
        out.insert(out.end(), std::make_move_iterator(extra.begin()), std::make_move_iterator(extra.end()));
    }
    return out;
}

std::vector<FeatureItem> FeatureRegistry::search(std::string_view query_utf8) const {
    const std::string q = to_lower_ascii(query_utf8);
    std::vector<FeatureItem> out;
    std::vector<SearchProviderFn> providers;
    {
        std::lock_guard lock(mu_);
        for (const auto& it : items_) {
            if (it.kind == FeatureKind::Submenu) continue;
            if (q.empty()) {
                out.push_back(it);
                continue;
            }
            const std::string label = to_lower_ascii(i18n::tr(it.label_key));
            const std::string id_low = to_lower_ascii(it.id);
            const std::string desc = to_lower_ascii(i18n::tr(it.desc_key));
            if (label.find(q) != std::string::npos || id_low.find(q) != std::string::npos || desc.find(q) != std::string::npos) {
                out.push_back(it);
            }
        }
        if (q.size() >= 2 && out.size() < 64) {
            providers.reserve(search_providers_.size());
            for (const auto& kv : search_providers_) {
                if (kv.second) providers.push_back(kv.second);
            }
        }
    }
    for (const auto& fn : providers) {
        if (out.size() >= 64) break;
        fn(q, out, 64 - out.size());
    }
    return out;
}

std::vector<FeatureItem> FeatureRegistry::favourite_items() const {
    std::lock_guard lock(mu_);
    std::vector<FeatureItem> out;
    for (const auto& fav_id : favourites_) {
        for (const auto& it : items_) {
            if (it.id == fav_id) {
                out.push_back(it);
                break;
            }
        }
    }
    return out;
}

const FeatureItem* FeatureRegistry::find_item(std::string_view id) const {
    std::lock_guard lock(mu_);
    auto it = item_index_.find(std::string(id));
    if (it != item_index_.end() && it->second < items_.size()) {
        return &items_[it->second];
    }
    return nullptr;
}

bool FeatureRegistry::page_has_active_toggle(std::string_view page_id, int depth) const {
    if (depth > 4) return false;
    std::vector<std::function<float()>> getters;
    std::vector<std::string> child_pages;
    {
        std::lock_guard lock(mu_);
        for (const auto& it : items_) {
            if (it.page_id != page_id) continue;
            if (it.kind == FeatureKind::Toggle && it.getter) {
                getters.push_back(it.getter);
            } else if (it.kind == FeatureKind::Submenu && !it.target_page_id.empty()) {
                child_pages.push_back(it.target_page_id);
            }
        }
    }
    for (const auto& g : getters) {
        if (g() > 0.5f) return true;
    }
    for (const auto& cp : child_pages) {
        if (page_has_active_toggle(cp, depth + 1)) return true;
    }
    return false;
}

void FeatureRegistry::turn_everything_off() {
    std::vector<std::function<void(float)>> setters;
    {
        std::lock_guard lock(mu_);
        for (const auto& it : items_) {
            if (it.kind == FeatureKind::Toggle && it.setter &&
                !has_flag(it.flags, FeatureFlag::ReadOnly) &&
                !has_flag(it.flags, FeatureFlag::UnavailableInBuild)) {
                setters.push_back(it.setter);
            }
        }
    }
    for (const auto& s : setters) {
        s(0.0f);
    }
}

bool FeatureRegistry::set_value(std::string_view id, float val) {
    std::function<void(float)> fn;
    {
        std::lock_guard lock(mu_);
        auto idx_it = item_index_.find(std::string(id));
        if (idx_it != item_index_.end() && idx_it->second < items_.size()) {
            const auto& it = items_[idx_it->second];
            if (has_flag(it.flags, FeatureFlag::ReadOnly) || has_flag(it.flags, FeatureFlag::UnavailableInBuild)) {
                return false;
            }
            fn = it.setter;
        }
    }
    if (!fn) return false;
    fn(val);
    return true;
}

bool FeatureRegistry::get_value(std::string_view id, float& out_val) const {
    std::function<float()> fn;
    {
        std::lock_guard lock(mu_);
        auto idx_it = item_index_.find(std::string(id));
        if (idx_it != item_index_.end() && idx_it->second < items_.size()) {
            fn = items_[idx_it->second].getter;
        }
    }
    if (!fn) return false;
    out_val = fn();
    return true;
}

bool FeatureRegistry::invoke_action(std::string_view id, uint64_t arg) {
    std::function<void(uint64_t)> fn;
    {
        std::lock_guard lock(mu_);
        auto idx_it = item_index_.find(std::string(id));
        if (idx_it != item_index_.end() && idx_it->second < items_.size()) {
            const auto& it = items_[idx_it->second];
            if (has_flag(it.flags, FeatureFlag::UnavailableInBuild)) return false;
            fn = it.action;
        }
    }
    if (!fn) return false;
    fn(arg);
    return true;
}

bool FeatureRegistry::is_favourite(std::string_view id) const {
    std::lock_guard lock(mu_);
    return std::find(favourites_.begin(), favourites_.end(), id) != favourites_.end();
}

bool FeatureRegistry::toggle_favourite(std::string_view id) {
    bool added = false;
    {
        std::lock_guard lock(mu_);
        auto it = std::find(favourites_.begin(), favourites_.end(), id);
        if (it != favourites_.end()) {
            favourites_.erase(it);
            added = false;
        } else {
            favourites_.emplace_back(id);
            added = true;
        }
    }
    save_favourites();
    return added;
}

void FeatureRegistry::move_favourite(std::string_view id, int delta) {
    {
        std::lock_guard lock(mu_);
        auto it = std::find(favourites_.begin(), favourites_.end(), id);
        if (it == favourites_.end()) return;
        const ptrdiff_t idx = it - favourites_.begin();
        const ptrdiff_t next = std::clamp<ptrdiff_t>(idx + delta, 0, static_cast<ptrdiff_t>(favourites_.size()) - 1);
        if (idx != next) {
            std::swap(favourites_[static_cast<size_t>(idx)], favourites_[static_cast<size_t>(next)]);
        }
    }
    save_favourites();
}

void FeatureRegistry::clear_favourites() {
    {
        std::lock_guard lock(mu_);
        favourites_.clear();
    }
    save_favourites();
}

void FeatureRegistry::load_favourites() {
    auto doc = json::parse_file(paths::favourites_json_path());
    if (!doc || !doc->is_array()) return;
    std::lock_guard lock(mu_);
    favourites_.clear();
    for (const auto& v : doc->as_array()) {
        if (v.is_string() && !v.as_string().empty()) {
            favourites_.push_back(v.as_string());
        }
    }
}

void FeatureRegistry::save_favourites() const {
    json::Array arr;
    {
        std::lock_guard lock(mu_);
        for (const auto& id : favourites_) {
            arr.emplace_back(id);
        }
    }
    json::write_file(paths::favourites_json_path(), json::Value(std::move(arr)), 2);
}

void FeatureRegistry::load_persisted_state(const std::filesystem::path& file_override) {
    const auto path = file_override.empty() ? (paths::user_data_root() / L"persisted_options.json") : file_override;
    auto doc = json::parse_file(path);
    if (!doc || !doc->is_object()) return;

    std::vector<std::pair<std::function<void(float)>, float>> pending;
    {
        std::lock_guard lock(mu_);
        for (const auto& [k, v] : doc->as_object()) {
            if (!v.is_number()) continue;
            auto it = item_index_.find(k);
            if (it == item_index_.end() || it->second >= items_.size()) continue;
            const auto& item = items_[it->second];
            if (!has_flag(item.flags, FeatureFlag::Persistable) || !item.setter) continue;
            pending.emplace_back(item.setter, static_cast<float>(v.as_number()));
        }
    }
    for (const auto& [fn, val] : pending) {
        fn(val);
    }
}

void FeatureRegistry::save_persisted_state(const std::filesystem::path& file_override) const {
    std::vector<std::pair<std::string, std::function<float()>>> getters;
    {
        std::lock_guard lock(mu_);
        for (const auto& it : items_) {
            if (has_flag(it.flags, FeatureFlag::Persistable) && it.getter &&
                (it.kind == FeatureKind::Toggle || it.kind == FeatureKind::FloatSlider ||
                 it.kind == FeatureKind::IntSlider || it.kind == FeatureKind::EnumCycle)) {
                getters.emplace_back(it.id, it.getter);
            }
        }
    }
    json::Object obj;
    for (const auto& [id, fn] : getters) {
        obj[id] = static_cast<double>(fn());
    }
    const auto path = file_override.empty() ? (paths::user_data_root() / L"persisted_options.json") : file_override;
    json::write_file(path, json::Value(std::move(obj)), 2);
}

void FeatureRegistry::set_item_unavailable(std::string_view id, bool unavailable) {
    std::lock_guard lock(mu_);
    for (auto& it : items_) {
        if (it.id == id) {
            if (unavailable) {
                it.flags = it.flags | FeatureFlag::UnavailableInBuild;
            } else {
                it.flags = static_cast<FeatureFlag>(
                    static_cast<uint32_t>(it.flags) & ~static_cast<uint32_t>(FeatureFlag::UnavailableInBuild));
            }
            return;
        }
    }
}

std::string FeatureRegistry::export_capabilities_json(bool online_blocked) const {
    json::Object root;
    root["api_version"] = 1;
    root["online_blocked"] = online_blocked;
    json::Array arr;
    {
        std::lock_guard lock(mu_);
        for (const auto& it : items_) {
            if (it.kind == FeatureKind::Submenu) continue;
            json::Object entry;
            entry["id"] = it.id;
            entry["page"] = it.page_id;
            entry["kind"] = static_cast<int>(it.kind);
            entry["min"] = static_cast<double>(it.min_val);
            entry["max"] = static_cast<double>(it.max_val);
            entry["available"] = !online_blocked && !has_flag(it.flags, FeatureFlag::UnavailableInBuild);
            arr.emplace_back(std::move(entry));
        }
    }
    root["features"] = std::move(arr);
    return json::dump(json::Value(std::move(root)), 2);
}

} // namespace nvi
