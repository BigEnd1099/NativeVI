#pragma once
#include <filesystem>
#include <string>

namespace nvi::paths {

void init(const std::filesystem::path& install_dir_override = {});

[[nodiscard]] std::filesystem::path install_root();
[[nodiscard]] std::filesystem::path assets_dir();
[[nodiscard]] std::filesystem::path user_data_root();

[[nodiscard]] std::filesystem::path config_ini_path();
[[nodiscard]] std::filesystem::path keybinds_ini_path();
[[nodiscard]] std::filesystem::path favourites_json_path();
[[nodiscard]] std::filesystem::path log_file_path();

[[nodiscard]] std::string to_utf8(const std::filesystem::path& p);
[[nodiscard]] std::wstring to_wide(const std::string& utf8);
[[nodiscard]] std::string redact_username(std::string text);

} // namespace nvi::paths
