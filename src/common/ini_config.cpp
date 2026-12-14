// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/ini_config.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>

namespace nvi::cfg {

namespace {
std::string trim(std::string_view sv) {
    size_t a = 0;
    while (a < sv.size() && (sv[a] == ' ' || sv[a] == '\t' || sv[a] == '\r' || sv[a] == '\n')) ++a;
    size_t b = sv.size();
    while (b > a && (sv[b - 1] == ' ' || sv[b - 1] == '\t' || sv[b - 1] == '\r' || sv[b - 1] == '\n')) --b;
    return std::string(sv.substr(a, b - a));
}
} // namespace

bool IniConfig::load(const std::filesystem::path& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    std::string raw;
    char buf[4096];
    while (size_t n = std::fread(buf, 1, sizeof(buf), f)) {
        raw.append(buf, n);
    }
    std::fclose(f);

    if (raw.size() >= 3 &&
        static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB &&
        static_cast<unsigned char>(raw[2]) == 0xBF) {
        raw.erase(0, 3);
    }

    std::istringstream iss(raw);
    std::string line;
    std::string current_section = "general";
    while (std::getline(iss, line)) {
        std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') continue;
        if (t.front() == '[' && t.back() == ']') {
            current_section = trim(std::string_view(t).substr(1, t.size() - 2));
            continue;
        }
        const size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(std::string_view(t).substr(0, eq));
        std::string val = trim(std::string_view(t).substr(eq + 1));
        if (!key.empty()) {
            sections_[current_section][key] = std::move(val);
        }
    }
    return true;
}

bool IniConfig::save(const std::filesystem::path& path) const {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ostringstream oss;
    for (const auto& [sec, kv] : sections_) {
        oss << "[" << sec << "]\n";
        for (const auto& [k, v] : kv) {
            oss << k << " = " << v << "\n";
        }
        oss << "\n";
    }
    const std::string out = oss.str();
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    const size_t written = std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return written == out.size();
}

void IniConfig::set_string(std::string section, std::string key, std::string value) {
    sections_[std::move(section)][std::move(key)] = std::move(value);
}

void IniConfig::set_bool(std::string section, std::string key, bool value) {
    set_string(std::move(section), std::move(key), value ? "true" : "false");
}

void IniConfig::set_int(std::string section, std::string key, int64_t value) {
    set_string(std::move(section), std::move(key), std::to_string(value));
}

void IniConfig::set_float(std::string section, std::string key, float value) {
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "%.4f", value);
    set_string(std::move(section), std::move(key), buf);
}

std::string IniConfig::get_string(std::string_view section, std::string_view key, std::string_view fallback) const {
    auto sit = sections_.find(section);
    if (sit == sections_.end()) return std::string(fallback);
    auto kit = sit->second.find(key);
    if (kit == sit->second.end()) return std::string(fallback);
    return kit->second;
}

bool IniConfig::get_bool(std::string_view section, std::string_view key, bool fallback) const {
    const std::string v = get_string(section, key, "");
    if (v.empty()) return fallback;
    if (v == "1" || v == "true" || v == "TRUE" || v == "yes" || v == "on") return true;
    if (v == "0" || v == "false" || v == "FALSE" || v == "no" || v == "off") return false;
    return fallback;
}

int64_t IniConfig::get_int(std::string_view section, std::string_view key, int64_t fallback) const {
    const std::string v = get_string(section, key, "");
    if (v.empty()) return fallback;
    try {
        size_t idx = 0;
        int64_t parsed = std::stoll(v, &idx, 0);
        return idx > 0 ? parsed : fallback;
    } catch (...) {
        return fallback;
    }
}

float IniConfig::get_float(std::string_view section, std::string_view key, float fallback) const {
    const std::string v = get_string(section, key, "");
    if (v.empty()) return fallback;
    try {
        size_t idx = 0;
        float parsed = std::stof(v, &idx);
        return idx > 0 ? parsed : fallback;
    } catch (...) {
        return fallback;
    }
}

} // namespace nvi::cfg
