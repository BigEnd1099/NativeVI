// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/paths.hpp"
#include <windows.h>
#include <shlobj.h>
#include <mutex>

namespace nvi::paths {

namespace {
std::mutex g_path_mu;
std::filesystem::path g_install_root;
std::filesystem::path g_user_root;
std::string g_username_utf8;

std::string get_env_utf8(const wchar_t* name) {
    DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed <= 1) return {};
    std::wstring buf(needed, L'\0');
    DWORD got = GetEnvironmentVariableW(name, buf.data(), needed);
    if (got == 0 || got >= needed) return {};
    buf.resize(got);
    return to_utf8(std::filesystem::path(buf));
}

void ensure_initialized_locked() {
    if (g_install_root.empty()) {
        wchar_t mod_path[MAX_PATH]{};
        HMODULE self = nullptr;
        GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&ensure_initialized_locked),
            &self);
        if (GetModuleFileNameW(self, mod_path, MAX_PATH) > 0) {
            g_install_root = std::filesystem::path(mod_path).parent_path();
        } else {
            g_install_root = std::filesystem::current_path();
        }
    }

    if (g_user_root.empty()) {
        if (auto override_dir = get_env_utf8(L"NATIVEVI_USER_DIR"); !override_dir.empty()) {
            g_user_root = to_wide(override_dir);
        } else {
            PWSTR local_app = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app)) && local_app) {
                g_user_root = std::filesystem::path(local_app) / L"NativeVI";
                CoTaskMemFree(local_app);
            } else if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppDataLow, 0, nullptr, &local_app)) && local_app) {
                g_user_root = std::filesystem::path(local_app) / L"NativeVI";
                CoTaskMemFree(local_app);
            } else {
                g_user_root = g_install_root / L"user_data";
            }
        }
        std::error_code ec;
        std::filesystem::create_directories(g_user_root, ec);
        std::filesystem::create_directories(g_user_root / L"logs", ec);
        std::filesystem::create_directories(g_user_root / L"locales", ec);
    }

    if (g_username_utf8.empty()) {
        wchar_t user[256]{};
        DWORD len = 256;
        if (GetUserNameW(user, &len) && len > 1) {
            g_username_utf8 = to_utf8(std::filesystem::path(user));
        }
    }
}
} // namespace

void init(const std::filesystem::path& install_dir_override) {
    std::lock_guard lock(g_path_mu);
    if (!install_dir_override.empty()) {
        g_install_root = install_dir_override;
    }
    g_user_root.clear();
    ensure_initialized_locked();
}

std::filesystem::path install_root() {
    std::lock_guard lock(g_path_mu);
    ensure_initialized_locked();
    return g_install_root;
}

std::filesystem::path assets_dir() {
    return install_root() / L"assets";
}

std::filesystem::path user_data_root() {
    std::lock_guard lock(g_path_mu);
    ensure_initialized_locked();
    return g_user_root;
}

std::filesystem::path config_ini_path() { return user_data_root() / L"config.ini"; }
std::filesystem::path keybinds_ini_path() { return user_data_root() / L"keybinds.ini"; }
std::filesystem::path favourites_json_path() { return user_data_root() / L"favourites.json"; }
std::filesystem::path log_file_path() { return user_data_root() / L"logs" / L"nativevi.log"; }

std::string to_utf8(const std::filesystem::path& p) {
    const std::wstring& w = p.native();
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring to_wide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

std::string redact_username(std::string text) {
    std::string user;
    {
        std::lock_guard lock(g_path_mu);
        ensure_initialized_locked();
        user = g_username_utf8;
    }
    if (user.empty()) return text;
    // Case-insensitive replace of \Users\<user> or /Users/<user>
    auto replace_prefix = [&](std::string_view prefix, std::string_view replacement) {
        std::string needle = std::string(prefix) + user;
        size_t pos = 0;
        while (pos + needle.size() <= text.size()) {
            bool match = true;
            for (size_t i = 0; i < needle.size(); ++i) {
                char a = text[pos + i];
                char b = needle[i];
                if (a >= 'A' && a <= 'Z') a += ('a' - 'A');
                if (b >= 'A' && b <= 'Z') b += ('a' - 'A');
                if (a != b) { match = false; break; }
            }
            if (match) {
                bool boundary = (pos + needle.size() == text.size()) ||
                    text[pos + needle.size()] == '\\' || text[pos + needle.size()] == '/' ||
                    text[pos + needle.size()] == ' ' || text[pos + needle.size()] == '"';
                if (boundary) {
                    text.replace(pos, needle.size(), replacement);
                    pos += replacement.size();
                    continue;
                }
            }
            ++pos;
        }
    };
    replace_prefix("\\Users\\", "\\Users\\<USER>");
    replace_prefix("/Users/", "/Users/<USER>");
    return text;
}

} // namespace nvi::paths
