// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include <windows.h>
#include <cstdint>
#include <type_traits>

namespace {

INIT_ONCE g_sys_once = INIT_ONCE_STATIC_INIT;
HMODULE g_sys_version = nullptr;
HMODULE g_self_mod = nullptr;

struct VersionApi {
    BOOL  (WINAPI* GetFileVersionInfoA)(LPCSTR, DWORD, DWORD, LPVOID);
    BOOL  (WINAPI* GetFileVersionInfoByHandle)(DWORD, HANDLE, LPVOID*, PUINT);
    BOOL  (WINAPI* GetFileVersionInfoExA)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
    BOOL  (WINAPI* GetFileVersionInfoExW)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
    DWORD (WINAPI* GetFileVersionInfoSizeA)(LPCSTR, LPDWORD);
    DWORD (WINAPI* GetFileVersionInfoSizeExA)(DWORD, LPCSTR, LPDWORD);
    DWORD (WINAPI* GetFileVersionInfoSizeExW)(DWORD, LPCWSTR, LPDWORD);
    DWORD (WINAPI* GetFileVersionInfoSizeW)(LPCWSTR, LPDWORD);
    BOOL  (WINAPI* GetFileVersionInfoW)(LPCWSTR, DWORD, DWORD, LPVOID);
    DWORD (WINAPI* VerFindFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
    DWORD (WINAPI* VerFindFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
    DWORD (WINAPI* VerInstallFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
    DWORD (WINAPI* VerInstallFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
    DWORD (WINAPI* VerLanguageNameA)(DWORD, LPSTR, DWORD);
    DWORD (WINAPI* VerLanguageNameW)(DWORD, LPWSTR, DWORD);
    BOOL  (WINAPI* VerQueryValueA)(LPCVOID, LPCSTR, LPVOID*, PUINT);
    BOOL  (WINAPI* VerQueryValueW)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
} g_ver{};

BOOL CALLBACK init_system_version(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t sys_dir[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(sys_dir, MAX_PATH);
    if (n == 0 || n + 14 >= MAX_PATH) return FALSE;
    lstrcatW(sys_dir, L"\\version.dll");
    g_sys_version = LoadLibraryExW(sys_dir, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_sys_version) return FALSE;

    auto resolve = [&](auto& fn, const char* name) {
        fn = reinterpret_cast<std::decay_t<decltype(fn)>>(GetProcAddress(g_sys_version, name));
    };
    resolve(g_ver.GetFileVersionInfoA, "GetFileVersionInfoA");
    resolve(g_ver.GetFileVersionInfoByHandle, "GetFileVersionInfoByHandle");
    resolve(g_ver.GetFileVersionInfoExA, "GetFileVersionInfoExA");
    resolve(g_ver.GetFileVersionInfoExW, "GetFileVersionInfoExW");
    resolve(g_ver.GetFileVersionInfoSizeA, "GetFileVersionInfoSizeA");
    resolve(g_ver.GetFileVersionInfoSizeExA, "GetFileVersionInfoSizeExA");
    resolve(g_ver.GetFileVersionInfoSizeExW, "GetFileVersionInfoSizeExW");
    resolve(g_ver.GetFileVersionInfoSizeW, "GetFileVersionInfoSizeW");
    resolve(g_ver.GetFileVersionInfoW, "GetFileVersionInfoW");
    resolve(g_ver.VerFindFileA, "VerFindFileA");
    resolve(g_ver.VerFindFileW, "VerFindFileW");
    resolve(g_ver.VerInstallFileA, "VerInstallFileA");
    resolve(g_ver.VerInstallFileW, "VerInstallFileW");
    resolve(g_ver.VerLanguageNameA, "VerLanguageNameA");
    resolve(g_ver.VerLanguageNameW, "VerLanguageNameW");
    resolve(g_ver.VerQueryValueA, "VerQueryValueA");
    resolve(g_ver.VerQueryValueW, "VerQueryValueW");
    return TRUE;
}

void ensure_sys() {
    InitOnceExecuteOnce(&g_sys_once, init_system_version, nullptr, nullptr);
}

DWORD WINAPI bootstrap_thread(LPVOID) {
    wchar_t base[MAX_PATH]{};
    if (GetModuleFileNameW(g_self_mod, base, MAX_PATH) == 0) return 0;
    wchar_t* slash = wcsrchr(base, L'\\');
    if (!slash) return 0;
    *(slash + 1) = L'\0';

    const wchar_t* candidates[] = {
        L"NativeVI.asi",
        L"mods\\NativeVI.asi",
        L"plugins\\NativeVI.asi"
    };
    for (const wchar_t* rel : candidates) {
        wchar_t full[MAX_PATH]{};
        if (lstrlenW(base) + lstrlenW(rel) + 1 >= MAX_PATH) continue;
        lstrcpyW(full, base);
        lstrcatW(full, rel);
        if (GetFileAttributesW(full) != INVALID_FILE_ATTRIBUTES) {
            LoadLibraryW(full);
            break;
        }
    }
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self_mod = hinst;
        DisableThreadLibraryCalls(hinst);
        HANDLE th = CreateThread(nullptr, 0, bootstrap_thread, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (reserved != nullptr) {
            return TRUE; // Process terminating — do not touch FreeLibrary or loader lock
        }
        if (g_sys_version) {
            FreeLibrary(g_sys_version);
            g_sys_version = nullptr;
        }
    }
    return TRUE;
}

extern "C" {
BOOL WINAPI NVI_GetFileVersionInfoA(LPCSTR a, DWORD b, DWORD c, LPVOID d) {
    ensure_sys();
    return g_ver.GetFileVersionInfoA ? g_ver.GetFileVersionInfoA(a, b, c, d) : FALSE;
}
BOOL WINAPI NVI_GetFileVersionInfoByHandle(DWORD a, HANDLE b, LPVOID* c, PUINT d) {
    ensure_sys();
    return g_ver.GetFileVersionInfoByHandle ? g_ver.GetFileVersionInfoByHandle(a, b, c, d) : FALSE;
}
BOOL WINAPI NVI_GetFileVersionInfoExA(DWORD a, LPCSTR b, DWORD c, DWORD d, LPVOID e) {
    ensure_sys();
    return g_ver.GetFileVersionInfoExA ? g_ver.GetFileVersionInfoExA(a, b, c, d, e) : FALSE;
}
BOOL WINAPI NVI_GetFileVersionInfoExW(DWORD a, LPCWSTR b, DWORD c, DWORD d, LPVOID e) {
    ensure_sys();
    return g_ver.GetFileVersionInfoExW ? g_ver.GetFileVersionInfoExW(a, b, c, d, e) : FALSE;
}
DWORD WINAPI NVI_GetFileVersionInfoSizeA(LPCSTR a, LPDWORD b) {
    ensure_sys();
    return g_ver.GetFileVersionInfoSizeA ? g_ver.GetFileVersionInfoSizeA(a, b) : 0;
}
DWORD WINAPI NVI_GetFileVersionInfoSizeExA(DWORD a, LPCSTR b, LPDWORD c) {
    ensure_sys();
    return g_ver.GetFileVersionInfoSizeExA ? g_ver.GetFileVersionInfoSizeExA(a, b, c) : 0;
}
DWORD WINAPI NVI_GetFileVersionInfoSizeExW(DWORD a, LPCWSTR b, LPDWORD c) {
    ensure_sys();
    return g_ver.GetFileVersionInfoSizeExW ? g_ver.GetFileVersionInfoSizeExW(a, b, c) : 0;
}
DWORD WINAPI NVI_GetFileVersionInfoSizeW(LPCWSTR a, LPDWORD b) {
    ensure_sys();
    return g_ver.GetFileVersionInfoSizeW ? g_ver.GetFileVersionInfoSizeW(a, b) : 0;
}
BOOL WINAPI NVI_GetFileVersionInfoW(LPCWSTR a, DWORD b, DWORD c, LPVOID d) {
    ensure_sys();
    return g_ver.GetFileVersionInfoW ? g_ver.GetFileVersionInfoW(a, b, c, d) : FALSE;
}
DWORD WINAPI NVI_VerFindFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h) {
    ensure_sys();
    return g_ver.VerFindFileA ? g_ver.VerFindFileA(a, b, c, d, e, f, g, h) : 0;
}
DWORD WINAPI NVI_VerFindFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h) {
    ensure_sys();
    return g_ver.VerFindFileW ? g_ver.VerFindFileW(a, b, c, d, e, f, g, h) : 0;
}
DWORD WINAPI NVI_VerInstallFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPCSTR e, LPCSTR f, LPSTR g, PUINT h) {
    ensure_sys();
    return g_ver.VerInstallFileA ? g_ver.VerInstallFileA(a, b, c, d, e, f, g, h) : 0;
}
DWORD WINAPI NVI_VerInstallFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, LPCWSTR f, LPWSTR g, PUINT h) {
    ensure_sys();
    return g_ver.VerInstallFileW ? g_ver.VerInstallFileW(a, b, c, d, e, f, g, h) : 0;
}
DWORD WINAPI NVI_VerLanguageNameA(DWORD a, LPSTR b, DWORD c) {
    ensure_sys();
    return g_ver.VerLanguageNameA ? g_ver.VerLanguageNameA(a, b, c) : 0;
}
DWORD WINAPI NVI_VerLanguageNameW(DWORD a, LPWSTR b, DWORD c) {
    ensure_sys();
    return g_ver.VerLanguageNameW ? g_ver.VerLanguageNameW(a, b, c) : 0;
}
BOOL WINAPI NVI_VerQueryValueA(LPCVOID a, LPCSTR b, LPVOID* c, PUINT d) {
    ensure_sys();
    return g_ver.VerQueryValueA ? g_ver.VerQueryValueA(a, b, c, d) : FALSE;
}
BOOL WINAPI NVI_VerQueryValueW(LPCVOID a, LPCWSTR b, LPVOID* c, PUINT d) {
    ensure_sys();
    return g_ver.VerQueryValueW ? g_ver.VerQueryValueW(a, b, c, d) : FALSE;
}
}
