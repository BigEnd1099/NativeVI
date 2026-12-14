// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace nvi::cfg {

class IniConfig {
public:
    bool load(const std::filesystem::path& path);
    bool save(const std::filesystem::path& path) const;

    void set_string(std::string section, std::string key, std::string value);
    void set_bool(std::string section, std::string key, bool value);
    void set_int(std::string section, std::string key, int64_t value);
    void set_float(std::string section, std::string key, float value);

    [[nodiscard]] std::string get_string(std::string_view section, std::string_view key, std::string_view fallback = "") const;
    [[nodiscard]] bool get_bool(std::string_view section, std::string_view key, bool fallback = false) const;
    [[nodiscard]] int64_t get_int(std::string_view section, std::string_view key, int64_t fallback = 0) const;
    [[nodiscard]] float get_float(std::string_view section, std::string_view key, float fallback = 0.0f) const;

    [[nodiscard]] const std::map<std::string, std::map<std::string, std::string, std::less<>>, std::less<>>& sections() const noexcept {
        return sections_;
    }

private:
    std::map<std::string, std::map<std::string, std::string, std::less<>>, std::less<>> sections_;
};

} // namespace nvi::cfg
