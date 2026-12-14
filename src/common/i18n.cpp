// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/i18n.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include <algorithm>
#include <mutex>
#include <unordered_map>

namespace nvi::i18n {

namespace {
struct LoadedPack {
    LocaleInfo info;
    std::unordered_map<std::string, std::string> strings;
};

std::mutex g_i18n_mu;
std::unordered_map<std::string, LoadedPack> g_packs;
std::string g_active_code = "en-US";

void scan_dir(const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return;
    }
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() != L".json") continue;

        auto parsed = json::parse_file(entry.path());
        if (!parsed || !parsed->is_object()) {
            NVI_LOG_WARN("i18n: invalid JSON locale file skipped");
            continue;
        }

        std::string code = parsed->get_string("code", "");
        if (code.empty()) {
            code = paths::to_utf8(entry.path().stem());
        }
        std::string name = parsed->get_string("display_name", code);

        LoadedPack pack;
        pack.info = LocaleInfo{code, name, entry.path()};

        if (const auto* strs = parsed->find("strings"); strs && strs->is_object()) {
            for (const auto& [k, v] : strs->as_object()) {
                if (v.is_string()) {
                    pack.strings.insert_or_assign(k, v.as_string());
                }
            }
        }
        g_packs.insert_or_assign(code, std::move(pack));
    }
}
} // namespace

void refresh_locales() {
    std::lock_guard lock(g_i18n_mu);
    g_packs.clear();
    scan_dir(paths::assets_dir() / L"locales");
    scan_dir(paths::install_root() / L"NativeVI_Core" / L"assets" / L"locales");
    scan_dir(paths::user_data_root() / L"locales");
    if (g_packs.find(g_active_code) == g_packs.end()) {
        if (g_packs.find("en-US") != g_packs.end()) {
            g_active_code = "en-US";
        } else if (!g_packs.empty()) {
            g_active_code = g_packs.begin()->first;
        }
    }
}

bool set_active_locale(std::string_view code) {
    std::lock_guard lock(g_i18n_mu);
    auto it = g_packs.find(std::string(code));
    if (it == g_packs.end()) return false;
    g_active_code = it->first;
    return true;
}

std::string active_locale_code() {
    std::lock_guard lock(g_i18n_mu);
    return g_active_code;
}

std::vector<LocaleInfo> available_locales() {
    std::lock_guard lock(g_i18n_mu);
    std::vector<LocaleInfo> out;
    out.reserve(g_packs.size());
    for (const auto& [_, pack] : g_packs) {
        out.push_back(pack.info);
    }
    std::sort(out.begin(), out.end(), [](const LocaleInfo& a, const LocaleInfo& b) {
        if (a.code == "en-US") return true;
        if (b.code == "en-US") return false;
        return a.code < b.code;
    });
    return out;
}

const char* tr(std::string_view key) {
    std::lock_guard lock(g_i18n_mu);
    auto find_in = [&](const std::string& code) -> const std::string* {
        auto pit = g_packs.find(code);
        if (pit == g_packs.end()) return nullptr;
        auto sit = pit->second.strings.find(std::string(key));
        return sit == pit->second.strings.end() ? nullptr : &sit->second;
    };

    if (const std::string* s = find_in(g_active_code)) {
        return s->c_str();
    }
    if (g_active_code != "en-US") {
        if (const std::string* s = find_in("en-US")) {
            return s->c_str();
        }
    }

    // Cache unknown key fallback so returned pointer remains valid
    static std::unordered_map<std::string, std::string> s_unknown_cache;
    auto [it, _] = s_unknown_cache.emplace(std::string(key), std::string(key));
    return it->second.c_str();
}

} // namespace nvi::i18n
