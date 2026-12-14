// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <MinHook.h>

#include "nativevi/host_bridge.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>

namespace {

// Minimal binary-compatible VISE ABI 1.1 header slice (cleanroom implementation)
#pragma pack(push, 8)
struct ViseHostApiSlice {
    uint32_t size;
    uint16_t abi_major;
    uint16_t abi_minor;
    void (*log)(int level, const char* utf8_msg);
    int32_t (*query_capability)(const char* name);
    int32_t (*register_tick)(void (*fn)(void*, double), void* user, uint64_t* out_handle);
    void (*unregister_tick)(uint64_t handle);
};
struct VisePluginInfoSlice {
    uint32_t size;
    char name[64];
    char version[32];
    char author[64];
};
#pragma pack(pop)

// Resident hot-reload synchronization gate (never unloaded until process exit)
std::atomic<bool> g_draining{false};
std::atomic<int32_t> g_in_flight{0};
std::atomic<const NviCoreCallbacksV1*> g_core_cb{nullptr};
NviCoreCallbacksV1 g_active_cb_storage{};

struct InFlightGuard {
    bool entered = false;
    InFlightGuard() noexcept {
        if (g_draining.load(std::memory_order_acquire)) return;
        g_in_flight.fetch_add(1, std::memory_order_acq_rel);
        if (g_draining.load(std::memory_order_acquire)) {
            g_in_flight.fetch_sub(1, std::memory_order_acq_rel);
            return;
        }
        entered = true;
    }
    ~InFlightGuard() noexcept {
        if (entered) {
            g_in_flight.fetch_sub(1, std::memory_order_acq_rel);
        }
    }
};

HMODULE g_self_module = nullptr;
HANDLE g_one_copy_mutex = nullptr;
bool g_one_copy_ok = false;
std::atomic<bool> g_shutting_down{false};
NviHostKind g_host_kind = NVI_HOST_STANDALONE;

std::filesystem::path g_install_dir;
std::filesystem::path g_core_src;
std::filesystem::path g_core_live_dir;
std::filesystem::path g_core_copy_path;

HMODULE g_core_dll = nullptr;
NviCoreShutdownFn g_core_shutdown_fn = nullptr;
FILETIME g_core_last_write{};

// Resident DX12/DXGI/WndProc state
std::atomic<IDXGISwapChain*> g_swapchain{nullptr};
std::atomic<ID3D12CommandQueue*> g_direct_queue{nullptr};
std::atomic<HWND> g_game_hwnd{nullptr};
WNDPROC g_orig_wndproc = nullptr;
bool g_dx12_hooks_installed = false;
bool g_logged_first_present = false;
bool g_logged_first_queue = false;

std::mutex g_queue_map_mu;
struct DeviceQueueEntry {
    ID3D12Device* dev = nullptr;
    ID3D12CommandQueue* queue = nullptr;
};
DeviceQueueEntry g_device_queues[16]{};

void write_log_line(const std::filesystem::path& path, const SYSTEMTIME& st, const char* msg) {
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    FILE* f = _wfopen(path.c_str(), L"ab");
    if (!f) return;
    std::fprintf(f, "[%02u:%02u:%02u.%03u] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    std::fclose(f);
}

void loader_log(const char* fmt, ...) {
    static std::mutex s_log_mu;
    std::lock_guard<std::mutex> lock(s_log_mu);
    char buf[1024]{};
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    if (!g_install_dir.empty()) {
        write_log_line(g_install_dir / L"NativeVI_loader.log", st, buf);
    }
    wchar_t local_app[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        write_log_line(std::filesystem::path(local_app) / L"NativeVI" / L"logs" / L"asi_loader.log", st, buf);
    }
}

std::atomic<bool> g_script_tick_started{false};

using ExecuteCommandListsFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);

ExecuteCommandListsFn g_orig_execute_cmd_lists = nullptr;
PresentFn g_orig_present = nullptr;
Present1Fn g_orig_present1 = nullptr;
ResizeBuffersFn g_orig_resize_buffers = nullptr;

// ViceHook host bindings
using ViceScriptRegisterFn = void(*)(HMODULE, void(*)());
using ViceScriptUnregisterFn = void(*)(HMODULE);
using ViceScriptWaitFn = void(*)(DWORD);
ViceScriptRegisterFn g_vh_register = nullptr;
ViceScriptUnregisterFn g_vh_unregister = nullptr;
ViceScriptWaitFn g_vh_wait = nullptr;
NviViceHookTable g_vicehook_table{};

const ViseHostApiSlice* g_vise_host = nullptr;
uint64_t g_vise_tick_handle = 0;
HANDLE g_watch_thread = nullptr;
HANDLE g_standalone_tick_thread = nullptr;

LRESULT CALLBACK hook_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // Always preserve Alt+F4 / Alt+Tab system behavior
    const bool alt_down = (GetKeyState(VK_MENU) & 0x8000) != 0;
    if (!alt_down && msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP) {
        InFlightGuard guard;
        if (guard.entered) {
            if (const auto* cb = g_core_cb.load(std::memory_order_acquire); cb && cb->on_wndproc) {
                if (cb->on_wndproc(hwnd, msg, static_cast<uintptr_t>(wp), static_cast<intptr_t>(lp)) != 0) {
                    return 0;
                }
            }
        }
    }
    return CallWindowProcW(g_orig_wndproc, hwnd, msg, wp, lp);
}

void ensure_wndproc_hooked(IDXGISwapChain* sc) {
    if (!sc) return;
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(sc->GetDesc(&desc)) || !desc.OutputWindow || !IsWindow(desc.OutputWindow)) return;
    if (desc.BufferDesc.Width < 200 || desc.BufferDesc.Height < 200) return;

    HWND prev_hwnd = g_game_hwnd.load(std::memory_order_acquire);
    if (prev_hwnd == desc.OutputWindow && g_orig_wndproc != nullptr) return;

    if (g_orig_wndproc && prev_hwnd && IsWindow(prev_hwnd)) {
        SetWindowLongPtrW(prev_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_orig_wndproc));
        g_orig_wndproc = nullptr;
    }
    g_game_hwnd.store(desc.OutputWindow, std::memory_order_release);
    g_orig_wndproc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(desc.OutputWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&hook_wndproc)));
    loader_log("WndProc hooked on hwnd=0x%p (%ux%u, orig=0x%p)",
               desc.OutputWindow, desc.BufferDesc.Width, desc.BufferDesc.Height, g_orig_wndproc);
}

ID3D12CommandQueue* resolve_queue_for_swapchain(IDXGISwapChain* sc) {
    if (!sc) return nullptr;
    ID3D12Device* sc_dev = nullptr;
    if (FAILED(sc->GetDevice(IID_PPV_ARGS(&sc_dev))) || !sc_dev) {
        return g_direct_queue.load(std::memory_order_acquire);
    }
    ID3D12CommandQueue* found = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_queue_map_mu);
        for (const auto& e : g_device_queues) {
            if (e.dev == sc_dev && e.queue) {
                found = e.queue;
                break;
            }
        }
    }
    sc_dev->Release();
    return found ? found : g_direct_queue.load(std::memory_order_acquire);
}

void STDMETHODCALLTYPE hook_execute_command_lists(
    ID3D12CommandQueue* self, UINT num_lists, ID3D12CommandList* const* lists) {
    if (self) {
        D3D12_COMMAND_QUEUE_DESC desc = self->GetDesc();
        if (desc.Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
            ID3D12Device* dev = nullptr;
            if (SUCCEEDED(self->GetDevice(IID_PPV_ARGS(&dev))) && dev) {
                std::lock_guard<std::mutex> lock(g_queue_map_mu);
                bool stored = false;
                for (auto& e : g_device_queues) {
                    if (e.dev == dev) {
                        e.queue = self;
                        stored = true;
                        break;
                    }
                }
                if (!stored) {
                    for (auto& e : g_device_queues) {
                        if (e.dev == nullptr) {
                            e.dev = dev;
                            e.queue = self;
                            stored = true;
                            break;
                        }
                    }
                }
                dev->Release();
            }
            if (g_direct_queue.load(std::memory_order_relaxed) == nullptr) {
                g_direct_queue.store(self, std::memory_order_release);
            }
            if (!g_logged_first_queue) {
                g_logged_first_queue = true;
                loader_log("Captured DIRECT command queue=0x%p", self);
            }
        }
    }
    g_orig_execute_cmd_lists(self, num_lists, lists);
}

void dispatch_present(IDXGISwapChain* sc, UINT sync_interval, UINT flags) {
    if (!sc || (flags & DXGI_PRESENT_TEST) != 0) return;
    DXGI_SWAP_CHAIN_DESC desc{};
    if (SUCCEEDED(sc->GetDesc(&desc)) && (desc.BufferDesc.Width < 200 || desc.BufferDesc.Height < 200)) {
        return;
    }

    g_swapchain.store(sc, std::memory_order_release);
    ensure_wndproc_hooked(sc);
    ID3D12CommandQueue* q = resolve_queue_for_swapchain(sc);
    if (!g_logged_first_present && q) {
        g_logged_first_present = true;
        loader_log("First Present paired with matching queue=0x%p on sc=0x%p (%ux%u fmt=%u)",
                   q, sc, desc.BufferDesc.Width, desc.BufferDesc.Height, static_cast<unsigned>(desc.BufferDesc.Format));
    }

    InFlightGuard guard;
    if (guard.entered) {
        if (const auto* cb = g_core_cb.load(std::memory_order_acquire); cb && cb->on_present) {
            cb->on_present(sc, q, sync_interval, flags);
        }
    }
}

HRESULT STDMETHODCALLTYPE hook_present(IDXGISwapChain* sc, UINT sync_interval, UINT flags) {
    thread_local bool s_in_present = false;
    if (!s_in_present && sc) {
        s_in_present = true;
        dispatch_present(sc, sync_interval, flags);
        s_in_present = false;
    }
    return g_orig_present(sc, sync_interval, flags);
}

HRESULT STDMETHODCALLTYPE hook_present1(
    IDXGISwapChain1* sc1, UINT sync_interval, UINT flags, const DXGI_PRESENT_PARAMETERS* params) {
    thread_local bool s_in_present1 = false;
    if (!s_in_present1 && sc1) {
        s_in_present1 = true;
        dispatch_present(sc1, sync_interval, flags);
        s_in_present1 = false;
    }
    return g_orig_present1(sc1, sync_interval, flags, params);
}

HRESULT STDMETHODCALLTYPE hook_resize_buffers(
    IDXGISwapChain* sc, UINT buffer_count, UINT width, UINT height, DXGI_FORMAT fmt, UINT flags) {
    {
        InFlightGuard guard;
        if (guard.entered) {
            if (const auto* cb = g_core_cb.load(std::memory_order_acquire); cb && cb->on_before_resize) {
                cb->on_before_resize(sc);
            }
        }
    }
    const HRESULT hr = g_orig_resize_buffers(sc, buffer_count, width, height, fmt, flags);
    if (SUCCEEDED(hr)) {
        InFlightGuard guard;
        if (guard.entered) {
            if (const auto* cb = g_core_cb.load(std::memory_order_acquire); cb && cb->on_after_resize) {
                cb->on_after_resize(sc);
            }
        }
    }
    return hr;
}

bool install_dx12_hooks() {
    if (g_dx12_hooks_installed) return true;

    HMODULE dxgi_mod = GetModuleHandleW(L"dxgi.dll");
    HMODULE d3d12_mod = GetModuleHandleW(L"d3d12.dll");
    if (!dxgi_mod || !d3d12_mod) {
        loader_log("install_dx12_hooks waiting: dxgi=%p d3d12=%p", dxgi_mod, d3d12_mod);
        return false;
    }

    using CreateDXGIFactory1Fn = HRESULT(WINAPI*)(REFIID, void**);
    using D3D12CreateDeviceFn = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
    auto create_factory_fn = reinterpret_cast<CreateDXGIFactory1Fn>(GetProcAddress(dxgi_mod, "CreateDXGIFactory1"));
    auto create_device_fn = reinterpret_cast<D3D12CreateDeviceFn>(GetProcAddress(d3d12_mod, "D3D12CreateDevice"));
    if (!create_factory_fn || !create_device_fn) {
        loader_log("install_dx12_hooks: missing exports factory=%p dev=%p", create_factory_fn, create_device_fn);
        return false;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"NativeVI_DummyDX12Wnd";
    RegisterClassExW(&wc);

    HWND dummy_hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!dummy_hwnd) {
        loader_log("install_dx12_hooks: CreateWindowExW failed err=%lu", GetLastError());
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return false;
    }

    bool ok = false;
    IDXGIFactory4* factory = nullptr;
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    IDXGISwapChain1* sc1 = nullptr;

    HRESULT hr = create_factory_fn(IID_PPV_ARGS(&factory));
    loader_log("install_dx12_hooks: Step1 CreateDXGIFactory1 hr=0x%08lX", static_cast<unsigned long>(hr));
    if (SUCCEEDED(hr) && factory) {
        hr = create_device_fn(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
        loader_log("install_dx12_hooks: Step2 D3D12CreateDevice(hw) hr=0x%08lX", static_cast<unsigned long>(hr));
        if (FAILED(hr)) {
            IDXGIAdapter* warp = nullptr;
            if (SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) && warp) {
                hr = create_device_fn(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
                warp->Release();
                loader_log("install_dx12_hooks: Step2b D3D12CreateDevice(warp) hr=0x%08lX", static_cast<unsigned long>(hr));
            }
        }
    }

    if (SUCCEEDED(hr) && device) {
        D3D12_COMMAND_QUEUE_DESC qd{};
        qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        hr = device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue));
        loader_log("install_dx12_hooks: Step3 CreateCommandQueue hr=0x%08lX", static_cast<unsigned long>(hr));
        if (SUCCEEDED(hr) && queue) {
            DXGI_SWAP_CHAIN_DESC1 sd{};
            sd.BufferCount = 2;
            sd.Width = 64;
            sd.Height = 64;
            sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            sd.SampleDesc.Count = 1;

            hr = factory->CreateSwapChainForHwnd(queue, dummy_hwnd, &sd, nullptr, nullptr, &sc1);
            loader_log("install_dx12_hooks: Step4 CreateSwapChainForHwnd hr=0x%08lX", static_cast<unsigned long>(hr));
            if (SUCCEEDED(hr) && sc1) {
                void** q_vt = *reinterpret_cast<void***>(queue);
                void** sc_vt = *reinterpret_cast<void***>(sc1);

                MH_Initialize();
                const MH_STATUS s0 = MH_CreateHook(q_vt[10], &hook_execute_command_lists, reinterpret_cast<void**>(&g_orig_execute_cmd_lists));
                const MH_STATUS s1 = MH_CreateHook(sc_vt[8], &hook_present, reinterpret_cast<void**>(&g_orig_present));
                const MH_STATUS s2 = MH_CreateHook(sc_vt[13], &hook_resize_buffers, reinterpret_cast<void**>(&g_orig_resize_buffers));
                const MH_STATUS s3 = MH_CreateHook(sc_vt[22], &hook_present1, reinterpret_cast<void**>(&g_orig_present1));
                loader_log("install_dx12_hooks: Step5 MH_CreateHook statuses=(%d,%d,%d,%d)", s0, s1, s2, s3);
                if (s0 == MH_OK && s1 == MH_OK && s2 == MH_OK && s3 == MH_OK) {
                    MH_EnableHook(MH_ALL_HOOKS);
                    g_dx12_hooks_installed = true;
                    ok = true;
                }
            }
        }
    }

    if (sc1) sc1->Release();
    if (queue) queue->Release();
    if (device) device->Release();
    if (factory) factory->Release();
    DestroyWindow(dummy_hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return ok;
}

void unload_core_safely() {
    g_draining.store(true, std::memory_order_release);
    g_core_cb.store(nullptr, std::memory_order_release);

    // Wait for any in-flight render/script/wndproc frames to exit NativeVI_Core.dll
    while (g_in_flight.load(std::memory_order_acquire) > 0) {
        SwitchToThread();
    }

    if (g_core_shutdown_fn) {
        g_core_shutdown_fn();
        g_core_shutdown_fn = nullptr;
    }
    if (g_core_dll) {
        FreeLibrary(g_core_dll);
        g_core_dll = nullptr;
    }
    if (!g_core_copy_path.empty()) {
        std::error_code ec;
        std::filesystem::remove(g_core_copy_path, ec);
        g_core_copy_path.clear();
    }
}

bool load_core_from_disk(const FILETIME& ft) {
    unload_core_safely();

    std::error_code ec;
    std::filesystem::create_directories(g_core_live_dir, ec);

    // Clean stale shadow copies from previous runs
    for (const auto& entry : std::filesystem::directory_iterator(g_core_live_dir, ec)) {
        if (entry.path().filename().wstring().rfind(L"live_", 0) == 0) {
            std::filesystem::remove(entry.path(), ec);
        }
    }

    wchar_t copy_name[64]{};
    std::swprintf(copy_name, 64, L"live_%llu.dll", static_cast<unsigned long long>(GetTickCount64()));
    g_core_copy_path = g_core_live_dir / copy_name;

    if (!CopyFileW(g_core_src.c_str(), g_core_copy_path.c_str(), FALSE)) {
        loader_log("CopyFileW failed for NativeVI_Core.dll (err=%lu)", GetLastError());
        return false;
    }

    g_core_dll = LoadLibraryW(g_core_copy_path.c_str());
    if (!g_core_dll) {
        loader_log("LoadLibraryW failed for shadow Core DLL (err=%lu)", GetLastError());
        std::filesystem::remove(g_core_copy_path, ec);
        g_core_copy_path.clear();
        return false;
    }

    auto init_fn = reinterpret_cast<NviCoreInitFn>(GetProcAddress(g_core_dll, "nvi_core_init"));
    g_core_shutdown_fn = reinterpret_cast<NviCoreShutdownFn>(GetProcAddress(g_core_dll, "nvi_core_shutdown"));
    if (!init_fn || !g_core_shutdown_fn) {
        loader_log("Core DLL missing nvi_core_init/shutdown exports");
        unload_core_safely();
        return false;
    }

    NviHostBridgeV1 bridge{};
    bridge.struct_size = sizeof(bridge);
    bridge.bridge_version = NATIVEVI_HOST_BRIDGE_VERSION;
    bridge.host_kind = static_cast<uint32_t>(g_host_kind);
    bridge.one_copy_ok = g_one_copy_ok ? 1u : 0u;
    bridge.install_dir = g_install_dir.c_str();
    bridge.swap_chain = g_swapchain.load(std::memory_order_acquire);
    bridge.command_queue = g_direct_queue.load(std::memory_order_acquire);
    bridge.game_hwnd = g_game_hwnd.load(std::memory_order_acquire);
    bridge.vicehook = g_vicehook_table;

    NviCoreCallbacksV1 cb{};
    cb.struct_size = sizeof(cb);
    const int32_t init_rc = init_fn(&bridge, &cb);
    if (init_rc != 0) {
        loader_log("nvi_core_init failed with rc=%d", init_rc);
        unload_core_safely();
        return false;
    }

    loader_log("NativeVI_Core.dll loaded successfully (host_kind=%u)", bridge.host_kind);
    g_active_cb_storage = cb;
    g_core_last_write = ft;
    g_core_cb.store(&g_active_cb_storage, std::memory_order_release);
    g_draining.store(false, std::memory_order_release);
    return true;
}

void resolve_paths() {
    wchar_t self_path[MAX_PATH]{};
    GetModuleFileNameW(g_self_module, self_path, MAX_PATH);
    std::filesystem::path p(self_path);
    std::filesystem::path dir = p.parent_path();
    // Handle VISE hot-reload copy folder (.vise-hot)
    if (_wcsicmp(dir.filename().c_str(), L".vise-hot") == 0) {
        dir = dir.parent_path();
    }
    g_install_dir = dir;
    g_core_src = g_install_dir / L"NativeVI_Core.dll";
    g_core_live_dir = g_install_dir / L"NativeVI_Core";
}

void resolve_core_fallbacks() {
    std::error_code ec;
    const auto subfolder = g_core_live_dir / L"NativeVI_Core.dll";
    const auto direct = g_install_dir / L"NativeVI_Core.dll";
    const auto nested = g_install_dir / L"NativeVI" / L"NativeVI_Core.dll";
    const auto parent = g_install_dir.parent_path() / L"NativeVI_Core.dll";
    if (std::filesystem::exists(subfolder, ec)) {
        g_core_src = subfolder;
    } else if (std::filesystem::exists(direct, ec)) {
        g_core_src = direct;
    } else if (std::filesystem::exists(nested, ec)) {
        g_install_dir = g_install_dir / L"NativeVI";
        g_core_src = nested;
        g_core_live_dir = g_install_dir / L"NativeVI_Core";
    } else if (std::filesystem::exists(parent, ec)) {
        g_install_dir = g_install_dir.parent_path();
        g_core_src = parent;
        g_core_live_dir = g_install_dir / L"NativeVI_Core";
    }
}

void detect_vicehook() {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return;
    g_host_kind = NVI_HOST_VICEHOOK;
    g_vh_register = reinterpret_cast<ViceScriptRegisterFn>(GetProcAddress(vh, "scriptRegister"));
    g_vh_unregister = reinterpret_cast<ViceScriptUnregisterFn>(GetProcAddress(vh, "scriptUnregister"));
    g_vh_wait = reinterpret_cast<ViceScriptWaitFn>(GetProcAddress(vh, "scriptWait"));
    g_vicehook_table.nativeInit = reinterpret_cast<decltype(NviViceHookTable::nativeInit)>(GetProcAddress(vh, "nativeInit"));
    g_vicehook_table.nativePush64 = reinterpret_cast<decltype(NviViceHookTable::nativePush64)>(GetProcAddress(vh, "nativePush64"));
    g_vicehook_table.nativeCall = reinterpret_cast<decltype(NviViceHookTable::nativeCall)>(GetProcAddress(vh, "nativeCall"));
    g_vicehook_table.nativeExists = reinterpret_cast<decltype(NviViceHookTable::nativeExists)>(GetProcAddress(vh, "nativeExists"));
    g_vicehook_table.getGameBase = reinterpret_cast<decltype(NviViceHookTable::getGameBase)>(GetProcAddress(vh, "getGameBase"));
    g_vicehook_table.getGameVersion = reinterpret_cast<decltype(NviViceHookTable::getGameVersion)>(GetProcAddress(vh, "getGameVersion"));
    g_vicehook_table.blockGameInput = reinterpret_cast<decltype(NviViceHookTable::blockGameInput)>(GetProcAddress(vh, "blockGameInput"));
    g_vicehook_table.showNotification = reinterpret_cast<decltype(NviViceHookTable::showNotification)>(GetProcAddress(vh, "showNotification"));
    g_vicehook_table.spawnObject = reinterpret_cast<decltype(NviViceHookTable::spawnObject)>(GetProcAddress(vh, "spawnObject"));
    g_vicehook_table.spawnPed = reinterpret_cast<decltype(NviViceHookTable::spawnPed)>(GetProcAddress(vh, "spawnPed"));
    g_vicehook_table.spawnVehicle = reinterpret_cast<decltype(NviViceHookTable::spawnVehicle)>(GetProcAddress(vh, "spawnVehicle"));
}

void dispatch_script_tick(double dt) {
    if (!g_script_tick_started.load(std::memory_order_relaxed)) {
        g_script_tick_started.store(true, std::memory_order_release);
    }
    InFlightGuard guard;
    if (!guard.entered) return;
    if (const auto* cb = g_core_cb.load(std::memory_order_acquire); cb && cb->on_script_tick) {
        cb->on_script_tick(dt);
    }
}

void vicehook_script_main() {
    LARGE_INTEGER freq{}, prev{}, now{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    while (!g_shutting_down.load(std::memory_order_acquire)) {
        QueryPerformanceCounter(&now);
        const double dt = static_cast<double>(now.QuadPart - prev.QuadPart) / static_cast<double>(freq.QuadPart);
        prev = now;
        dispatch_script_tick(dt);
        if (g_vh_wait) {
            g_vh_wait(0);
        } else {
            Sleep(16);
        }
    }
}

void vise_tick_callback(void*, double dt) {
    dispatch_script_tick(dt);
}

DWORD WINAPI standalone_tick_thread(LPVOID) {
    LARGE_INTEGER freq{}, prev{}, now{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    while (!g_shutting_down.load(std::memory_order_acquire)) {
        QueryPerformanceCounter(&now);
        const double dt = static_cast<double>(now.QuadPart - prev.QuadPart) / static_cast<double>(freq.QuadPart);
        prev = now;
        dispatch_script_tick(dt);
        Sleep(16);
    }
    return 0;
}

DWORD WINAPI core_watch_thread(LPVOID) {
    resolve_core_fallbacks();
    loader_log("core_watch_thread entered (host_kind=%u, core=%ls)",
               static_cast<unsigned>(g_host_kind), g_core_src.c_str());

    // Load NativeVI_Core.dll FIRST so input/logging/natives initialize immediately
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(g_core_src.c_str(), GetFileExInfoStandard, &fa)) {
        load_core_from_disk(fa.ftLastWriteTime);
    } else {
        loader_log("ERROR: NativeVI_Core.dll NOT FOUND at install_dir");
        if (g_vicehook_table.showNotification) {
            g_vicehook_table.showNotification("[NativeVI] ERROR: NativeVI_Core.dll missing next to NativeVI.asi!");
        }
    }

    int hook_retry_ticks = 0;
    while (!g_shutting_down.load(std::memory_order_acquire)) {
        if (!g_dx12_hooks_installed) {
            const bool ready_for_dx12 =
                (g_host_kind != NVI_HOST_VICEHOOK || g_script_tick_started.load(std::memory_order_acquire)) &&
                GetModuleHandleW(L"dxgi.dll") != nullptr &&
                GetModuleHandleW(L"d3d12.dll") != nullptr;
            if (ready_for_dx12 && (hook_retry_ticks++ % 4 == 0)) {
                install_dx12_hooks();
            }
        }
        Sleep(500);
        if (g_shutting_down.load(std::memory_order_acquire)) break;
        const auto subfolder_core = g_core_live_dir / L"NativeVI_Core.dll";
        if (GetFileAttributesExW(subfolder_core.c_str(), GetFileExInfoStandard, &fa) &&
            g_core_src != subfolder_core) {
            g_core_src = subfolder_core;
            g_core_last_write = {};
        }
        if (GetFileAttributesExW(g_core_src.c_str(), GetFileExInfoStandard, &fa)) {
            if (CompareFileTime(&fa.ftLastWriteTime, &g_core_last_write) != 0) {
                FILETIME now_ft{};
                GetSystemTimeAsFileTime(&now_ft);
                ULARGE_INTEGER a{now_ft.dwLowDateTime, now_ft.dwHighDateTime};
                ULARGE_INTEGER b{fa.ftLastWriteTime.dwLowDateTime, fa.ftLastWriteTime.dwHighDateTime};
                if (a.QuadPart > b.QuadPart + 10000000ULL) { // 1s settle time
                    load_core_from_disk(fa.ftLastWriteTime);
                }
            }
        }
    }
    return 0;
}

void start_common(bool inside_loader_lock = false) {
    wchar_t mtx_name[64]{};
    std::swprintf(mtx_name, 64, L"Local\\NativeVI_OneCopy_%lu", GetCurrentProcessId());
    g_one_copy_mutex = CreateMutexW(nullptr, FALSE, mtx_name);
    g_one_copy_ok = (g_one_copy_mutex != nullptr && GetLastError() != ERROR_ALREADY_EXISTS);
    if (!g_one_copy_ok) {
        return; // Another copy of NativeVI is already active in this process
    }

    resolve_paths();
    if (!inside_loader_lock) {
        loader_log("start_common: resolved install_dir");
    }
    g_watch_thread = CreateThread(nullptr, 0, core_watch_thread, nullptr, 0, nullptr);
}

void shutdown_common() {
    g_shutting_down.store(true, std::memory_order_release);
    if (g_watch_thread) {
        WaitForSingleObject(g_watch_thread, 1500);
        CloseHandle(g_watch_thread);
        g_watch_thread = nullptr;
    }
    if (g_standalone_tick_thread) {
        WaitForSingleObject(g_standalone_tick_thread, 1500);
        CloseHandle(g_standalone_tick_thread);
        g_standalone_tick_thread = nullptr;
    }
    if (g_orig_wndproc && g_game_hwnd.load(std::memory_order_acquire)) {
        SetWindowLongPtrW(g_game_hwnd.load(std::memory_order_acquire), GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_orig_wndproc));
        g_orig_wndproc = nullptr;
    }
    unload_core_safely();
    if (g_dx12_hooks_installed) {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
        g_dx12_hooks_installed = false;
    }
    if (g_one_copy_mutex) {
        CloseHandle(g_one_copy_mutex);
        g_one_copy_mutex = nullptr;
    }
}

} // namespace

// Exported to xinput1_4.dll proxy for selective controller button masking
extern "C" __declspec(dllexport) int nvi_filter_xinput_state(void* state_inout) {
    InFlightGuard guard;
    if (!guard.entered || !state_inout) return 0;
    if (const auto* cb = g_core_cb.load(std::memory_order_acquire); cb && cb->should_block_xinput) {
        return cb->should_block_xinput(state_inout);
    }
    return 0;
}

// ViceHook / classic ASI entry point
extern "C" __declspec(dllexport) void InitializeASI() {
    if (g_one_copy_mutex) return;
    detect_vicehook();
    start_common();
    if (!g_one_copy_ok) return;
    if (g_host_kind == NVI_HOST_VICEHOOK && g_vh_register) {
        g_vh_register(g_self_module, &vicehook_script_main);
    } else if (g_host_kind == NVI_HOST_STANDALONE) {
        g_standalone_tick_thread = CreateThread(nullptr, 0, standalone_tick_thread, nullptr, 0, nullptr);
    }
}

// VISE ABI 1.1 entry point
extern "C" __declspec(dllexport) int32_t vise_plugin_init(const ViseHostApiSlice* host, VisePluginInfoSlice* info) {
    if (!host || host->size < sizeof(ViseHostApiSlice) || host->abi_major != 1) {
        return -1;
    }
    if (info && info->size >= sizeof(VisePluginInfoSlice)) {
        std::snprintf(info->name, sizeof(info->name), "NativeVI");
        std::snprintf(info->version, sizeof(info->version), "0.1.0");
        std::snprintf(info->author, sizeof(info->author), "NativeVI Contributors");
    }
    g_vise_host = host;
    g_host_kind = NVI_HOST_VISE;
    start_common();
    if (!g_one_copy_ok) return 0;
    if (host->register_tick) {
        host->register_tick(&vise_tick_callback, nullptr, &g_vise_tick_handle);
    }
    return 0;
}

extern "C" __declspec(dllexport) void vise_plugin_shutdown(const ViseHostApiSlice* host) {
    if (host != g_vise_host) return;
    if (host && host->unregister_tick && g_vise_tick_handle) {
        host->unregister_tick(g_vise_tick_handle);
        g_vise_tick_handle = 0;
    }
    shutdown_common();
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self_module = hinst;
        DisableThreadLibraryCalls(hinst);
        if (GetModuleHandleW(L"ViceHook.dll")) {
            // ViceHook 0.3.2 loads .asi via LoadLibraryW without calling InitializeASI():
            // register script synchronously and defer file I/O / Core loading to core_watch_thread.
            if (!g_one_copy_mutex) {
                detect_vicehook();
                start_common(true);
                if (g_one_copy_ok && g_host_kind == NVI_HOST_VICEHOOK && g_vh_register) {
                    g_vh_register(g_self_module, &vicehook_script_main);
                }
            }
        } else if (!GetModuleHandleW(L"vise_core.dll")) {
            HANDLE th = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
                Sleep(150);
                InitializeASI();
                return 0;
            }, nullptr, 0, nullptr);
            if (th) CloseHandle(th);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        if (reserved != nullptr) {
            return TRUE;
        }
        if (g_host_kind == NVI_HOST_VICEHOOK && g_vh_unregister) {
            g_vh_unregister(g_self_module);
        }
        shutdown_common();
    }
    return TRUE;
}
