// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace nvi::i18n {

struct LocaleInfo {
    std::string code;         // e.g. "en-US", "pl-PL"
    std::string display_name; // e.g. "English (US)", "Polski (PL)"
    std::filesystem::path source_path;
};

// Scans <install_root>/assets/locales/*.json and %LOCALAPPDATA%\NativeVI\locales\*.json
// (user directory overrides bundled locales of the same code). Default locale is "en-US".
void refresh_locales();
bool set_active_locale(std::string_view code);

[[nodiscard]] std::string active_locale_code();
[[nodiscard]] std::vector<LocaleInfo> available_locales();

// Returns localized UTF-8 string for `key`, falling back to `en-US`, and finally to `key` itself.
[[nodiscard]] const char* tr(std::string_view key);

} // namespace nvi::i18n
