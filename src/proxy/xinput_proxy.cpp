// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include <windows.h>
#include <type_traits>

namespace {

INIT_ONCE g_sys_once = INIT_ONCE_STATIC_INIT;
HMODULE g_sys_xinput = nullptr;
HMODULE g_self_mod = nullptr;

using XInputBlockHookFn = int (*)(void* state_inout);
static volatile XInputBlockHookFn g_xinput_filter = nullptr;

struct XInputApi {
    DWORD (WINAPI* GetState)(DWORD, void*);
    DWORD (WINAPI* SetState)(DWORD, void*);
    DWORD (WINAPI* GetCapabilities)(DWORD, DWORD, void*);
    void  (WINAPI* Enable)(BOOL);
    DWORD (WINAPI* GetBatteryInformation)(DWORD, BYTE, void*);
    DWORD (WINAPI* GetKeystroke)(DWORD, DWORD, void*);
    DWORD (WINAPI* GetAudioDeviceIds)(DWORD, LPWSTR, UINT*, LPWSTR, UINT*);
} g_xi{};

BOOL CALLBACK init_system_xinput(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t sys_dir[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(sys_dir, MAX_PATH);
    if (n == 0 || n + 16 >= MAX_PATH) return FALSE;
    lstrcatW(sys_dir, L"\\xinput1_4.dll");
    g_sys_xinput = LoadLibraryExW(sys_dir, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_sys_xinput) return FALSE;

    auto resolve = [&](auto& fn, const char* name) {
        fn = reinterpret_cast<std::decay_t<decltype(fn)>>(GetProcAddress(g_sys_xinput, name));
    };
    resolve(g_xi.GetState, "XInputGetState");
    resolve(g_xi.SetState, "XInputSetState");
    resolve(g_xi.GetCapabilities, "XInputGetCapabilities");
    resolve(g_xi.Enable, "XInputEnable");
    resolve(g_xi.GetBatteryInformation, "XInputGetBatteryInformation");
    resolve(g_xi.GetKeystroke, "XInputGetKeystroke");
    resolve(g_xi.GetAudioDeviceIds, "XInputGetAudioDeviceIds");
    return TRUE;
}

void ensure_sys() {
    InitOnceExecuteOnce(&g_sys_once, init_system_xinput, nullptr, nullptr);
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
        L"plugins\\NativeVI.asi",
        L"..\\mods\\NativeVI.asi"
    };
    for (const wchar_t* rel : candidates) {
        wchar_t full[MAX_PATH]{};
        if (lstrlenW(base) + lstrlenW(rel) + 1 >= MAX_PATH) continue;
        lstrcpyW(full, base);
        lstrcatW(full, rel);
        if (GetFileAttributesW(full) != INVALID_FILE_ATTRIBUTES) {
            HMODULE asi = LoadLibraryW(full);
            if (asi) {
                g_xinput_filter = reinterpret_cast<XInputBlockHookFn>(
                    GetProcAddress(asi, "nvi_filter_xinput_state"));
            }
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
            return TRUE;
        }
        if (g_sys_xinput) {
            FreeLibrary(g_sys_xinput);
            g_sys_xinput = nullptr;
        }
    }
    return TRUE;
}

extern "C" {
DWORD WINAPI NVI_XInputGetState(DWORD user, void* state) {
    ensure_sys();
    DWORD rc = g_xi.GetState ? g_xi.GetState(user, state) : ERROR_DEVICE_NOT_CONNECTED;
    if (rc == ERROR_SUCCESS && state && g_xinput_filter) {
        g_xinput_filter(state);
    }
    return rc;
}
DWORD WINAPI NVI_XInputSetState(DWORD user, void* vibration) {
    ensure_sys();
    return g_xi.SetState ? g_xi.SetState(user, vibration) : ERROR_DEVICE_NOT_CONNECTED;
}
DWORD WINAPI NVI_XInputGetCapabilities(DWORD user, DWORD flags, void* caps) {
    ensure_sys();
    return g_xi.GetCapabilities ? g_xi.GetCapabilities(user, flags, caps) : ERROR_DEVICE_NOT_CONNECTED;
}
void WINAPI NVI_XInputEnable(BOOL enable) {
    ensure_sys();
    if (g_xi.Enable) g_xi.Enable(enable);
}
DWORD WINAPI NVI_XInputGetBatteryInformation(DWORD user, BYTE devType, void* info) {
    ensure_sys();
    return g_xi.GetBatteryInformation ? g_xi.GetBatteryInformation(user, devType, info) : ERROR_DEVICE_NOT_CONNECTED;
}
DWORD WINAPI NVI_XInputGetKeystroke(DWORD user, DWORD reserved, void* keystroke) {
    ensure_sys();
    return g_xi.GetKeystroke ? g_xi.GetKeystroke(user, reserved, keystroke) : ERROR_DEVICE_NOT_CONNECTED;
}
DWORD WINAPI NVI_XInputGetAudioDeviceIds(DWORD user, LPWSTR renderId, UINT* renderCnt, LPWSTR capId, UINT* capCnt) {
    ensure_sys();
    return g_xi.GetAudioDeviceIds ? g_xi.GetAudioDeviceIds(user, renderId, renderCnt, capId, capCnt) : ERROR_DEVICE_NOT_CONNECTED;
}
}
