// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include "nativevi/host_bridge.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

NviCoreCallbacksV1 g_cb{};
IDXGISwapChain3* g_sc = nullptr;
ID3D12CommandQueue* g_queue = nullptr;
ID3D12Device* g_device = nullptr;
ID3D12CommandAllocator* g_alloc[2]{};
ID3D12GraphicsCommandList* g_cmd = nullptr;
ID3D12DescriptorHeap* g_rtv_heap = nullptr;
ID3D12Resource* g_bb[2]{};
UINT g_rtv_stride = 0;
ID3D12Fence* g_fence = nullptr;
HANDLE g_fence_ev = nullptr;
uint64_t g_fence_val[2]{};
uint64_t g_next_fence = 1;
UINT g_width = 1440;
UINT g_height = 860;
bool g_running = true;

template <typename T>
void safe_release(T*& p) noexcept {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

void wait_gpu() {
    if (!g_queue || !g_fence || !g_fence_ev) return;
    const uint64_t v = g_next_fence++;
    if (SUCCEEDED(g_queue->Signal(g_fence, v)) && g_fence->GetCompletedValue() < v) {
        g_fence->SetEventOnCompletion(v, g_fence_ev);
        WaitForSingleObject(g_fence_ev, 3000);
    }
}

bool create_rtvs() {
    D3D12_CPU_DESCRIPTOR_HANDLE h = g_rtv_heap->GetCPUDescriptorHandleForHeapStart();
    for (UINT i = 0; i < 2; ++i) {
        if (FAILED(g_sc->GetBuffer(i, IID_PPV_ARGS(&g_bb[i])))) return false;
        g_device->CreateRenderTargetView(g_bb[i], nullptr, h);
        h.ptr += g_rtv_stride;
    }
    return true;
}

void release_rtvs() {
    safe_release(g_bb[0]);
    safe_release(g_bb[1]);
}

LRESULT CALLBACK preview_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_cb.on_wndproc) {
        if (g_cb.on_wndproc(hwnd, msg, static_cast<uintptr_t>(wp), static_cast<intptr_t>(lp)) != 0) {
            return 0;
        }
    }
    switch (msg) {
        case WM_SIZE:
            if (g_sc && wp != SIZE_MINIMIZED) {
                const UINT nw = LOWORD(lp);
                const UINT nh = HIWORD(lp);
                if (nw > 0 && nh > 0 && (nw != g_width || nh != g_height)) {
                    g_width = nw;
                    g_height = nh;
                    if (g_cb.on_before_resize) g_cb.on_before_resize(g_sc);
                    wait_gpu();
                    release_rtvs();
                    if (SUCCEEDED(g_sc->ResizeBuffers(2, g_width, g_height, DXGI_FORMAT_R8G8B8A8_UNORM, 0))) {
                        create_rtvs();
                        if (g_cb.on_after_resize) g_cb.on_after_resize(g_sc);
                    }
                }
            }
            return 0;
        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool init_d3d12(HWND hwnd, bool force_warp) {
    IDXGIFactory4* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;

    HRESULT dev_hr = E_FAIL;
    if (!force_warp) {
        dev_hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_device));
    }
    if (FAILED(dev_hr)) {
        IDXGIAdapter* warp = nullptr;
        if (SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)))) {
            dev_hr = D3D12CreateDevice(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_device));
            warp->Release();
        }
    }
    if (FAILED(dev_hr) || !g_device) {
        factory->Release();
        return false;
    }

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(g_device->CreateCommandQueue(&qd, IID_PPV_ARGS(&g_queue)))) {
        factory->Release();
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.BufferCount = 2;
    sd.Width = g_width;
    sd.Height = g_height;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.SampleDesc.Count = 1;

    IDXGISwapChain1* sc1 = nullptr;
    if (FAILED(factory->CreateSwapChainForHwnd(g_queue, hwnd, &sd, nullptr, nullptr, &sc1))) {
        factory->Release();
        return false;
    }
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    sc1->QueryInterface(IID_PPV_ARGS(&g_sc));
    sc1->Release();
    factory->Release();
    if (!g_sc) return false;

    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = 2;
    if (FAILED(g_device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_rtv_heap)))) return false;
    g_rtv_stride = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    for (UINT i = 0; i < 2; ++i) {
        if (FAILED(g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_alloc[i])))) {
            return false;
        }
    }
    if (FAILED(g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_alloc[0], nullptr, IID_PPV_ARGS(&g_cmd)))) {
        return false;
    }
    g_cmd->Close();

    if (FAILED(g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) return false;
    g_fence_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    return create_rtvs();
}

void render_preview_frame() {
    const UINT bb = g_sc->GetCurrentBackBufferIndex();
    if (g_fence_val[bb] != 0 && g_fence->GetCompletedValue() < g_fence_val[bb]) {
        g_fence->SetEventOnCompletion(g_fence_val[bb], g_fence_ev);
        WaitForSingleObject(g_fence_ev, 2000);
    }

    g_alloc[bb]->Reset();
    g_cmd->Reset(g_alloc[bb], nullptr);

    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = g_bb[bb];
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    g_cmd->ResourceBarrier(1, &b);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtv_heap->GetCPUDescriptorHandleForHeapStart();
    rtv.ptr += static_cast<SIZE_T>(bb) * g_rtv_stride;
    // Deep Linear backdrop canvas for Desktop Preview
    const float clear_col[4] = {0.031f, 0.035f, 0.051f, 1.0f};
    g_cmd->ClearRenderTargetView(rtv, clear_col, 0, nullptr);

    b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    g_cmd->ResourceBarrier(1, &b);
    g_cmd->Close();

    ID3D12CommandList* lists[] = {g_cmd};
    g_queue->ExecuteCommandLists(1, lists);

    if (g_cb.on_present) {
        g_cb.on_present(g_sc, g_queue, 1, 0);
    }

    g_sc->Present(1, 0);
    g_fence_val[bb] = g_next_fence++;
    g_queue->Signal(g_fence, g_fence_val[bb]);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hinst, HINSTANCE, PWSTR cmd_line, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    bool headless_smoke = false;
    int smoke_frames = 30;
    if (cmd_line) {
        std::wstring cl(cmd_line);
        if (cl.find(L"--headless-smoke-test") != std::wstring::npos) {
            headless_smoke = true;
        }
        const auto pos = cl.find(L"--frames ");
        if (pos != std::wstring::npos) {
            smoke_frames = std::max(1, _wtoi(cl.c_str() + pos + 9));
        }
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = preview_wndproc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"NativeVI_PreviewWindow";
    RegisterClassExW(&wc);

    RECT work_area{0, 0, 1920, 1080};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0)) {
        const UINT avail_w = static_cast<UINT>(std::max<LONG>(800, work_area.right - work_area.left - 48));
        const UINT avail_h = static_cast<UINT>(std::max<LONG>(600, work_area.bottom - work_area.top - 48));
        g_width = std::min(g_width, avail_w);
        g_height = std::min(g_height, avail_h);
    }

    RECT wr{0, 0, static_cast<LONG>(g_width), static_cast<LONG>(g_height)};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"NativeVI Preview - DirectX 12 Simulator (Linear UI)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        wr.right - wr.left, wr.bottom - wr.top, nullptr, nullptr, hinst, nullptr);
    if (!hwnd) return 1;

    if (!headless_smoke) {
        ShowWindow(hwnd, SW_SHOW);
    }

    if (!init_d3d12(hwnd, headless_smoke)) {
        DestroyWindow(hwnd);
        return 2;
    }

    wchar_t exe_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
    const auto install_dir = std::filesystem::path(exe_path).parent_path();
    const auto core_dll_path = install_dir / L"NativeVI_Core.dll";

    HMODULE core_dll = LoadLibraryW(core_dll_path.c_str());
    if (!core_dll) {
        DestroyWindow(hwnd);
        return 3;
    }

    auto init_fn = reinterpret_cast<NviCoreInitFn>(GetProcAddress(core_dll, "nvi_core_init"));
    auto shutdown_fn = reinterpret_cast<NviCoreShutdownFn>(GetProcAddress(core_dll, "nvi_core_shutdown"));
    if (!init_fn || !shutdown_fn) {
        FreeLibrary(core_dll);
        DestroyWindow(hwnd);
        return 4;
    }

    NviHostBridgeV1 bridge{};
    bridge.struct_size = sizeof(bridge);
    bridge.bridge_version = NATIVEVI_HOST_BRIDGE_VERSION;
    bridge.host_kind = NVI_HOST_PREVIEW;
    bridge.one_copy_ok = 1;
    const std::wstring dir_w = install_dir.wstring();
    bridge.install_dir = dir_w.c_str();
    bridge.swap_chain = g_sc;
    bridge.command_queue = g_queue;
    bridge.game_hwnd = hwnd;

    g_cb.struct_size = sizeof(g_cb);
    if (init_fn(&bridge, &g_cb) != 0) {
        FreeLibrary(core_dll);
        DestroyWindow(hwnd);
        return 5;
    }

    LARGE_INTEGER freq{}, prev{}, now{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    int frames_rendered = 0;
    MSG msg{};
    while (g_running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        QueryPerformanceCounter(&now);
        const double dt = static_cast<double>(now.QuadPart - prev.QuadPart) / static_cast<double>(freq.QuadPart);
        prev = now;

        if (g_cb.on_script_tick) {
            g_cb.on_script_tick(dt);
        }
        render_preview_frame();

        if (headless_smoke && ++frames_rendered >= smoke_frames) {
            break;
        }
    }

    const HRESULT dev_reason = g_device ? g_device->GetDeviceRemovedReason() : E_FAIL;

    g_cb = {};
    shutdown_fn();
    FreeLibrary(core_dll);

    wait_gpu();
    release_rtvs();
    safe_release(g_fence);
    if (g_fence_ev) CloseHandle(g_fence_ev);
    safe_release(g_cmd);
    safe_release(g_alloc[0]);
    safe_release(g_alloc[1]);
    safe_release(g_rtv_heap);
    safe_release(g_sc);
    safe_release(g_queue);
    safe_release(g_device);

    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, hinst);

    return SUCCEEDED(dev_reason) ? 0 : 6;
}
