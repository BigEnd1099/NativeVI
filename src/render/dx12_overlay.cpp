// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "render/dx12_overlay.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace nvi::render {

namespace {
template <typename T>
void safe_release(T*& p) noexcept {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

float compute_target_dpi(uint32_t screen_h, float ui_scale) noexcept {
    const float sh = std::max(480.0f, static_cast<float>(screen_h));
    return std::clamp(sh / 1080.0f, 0.92f, 2.25f) * std::clamp(ui_scale, 0.80f, 1.50f);
}

void build_linear_fonts(float dpi, ImFont*& out_sans, ImFont*& out_mono, ImFont*& out_title, ImFont*& out_section) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    io.Fonts->TexDesiredWidth = 2048;

    // Full Latin + Latin Extended-A/B for Polish (ąęćłńóśźż) and European locales
    static const ImWchar kGlyphRanges[] = {
        0x0020, 0x00FF,
        0x0100, 0x024F,
        0x2010, 0x203A, // dashes, ellipsis, bullets, single angle quotation marks (›)
        0x2190, 0x2193, // arrow glyphs
        0,
    };

    const auto bundled_dir = paths::assets_dir() / L"fonts";
    wchar_t win_dir[MAX_PATH]{};
    GetWindowsDirectoryW(win_dir, MAX_PATH);
    const std::filesystem::path win_fonts_dir = std::filesystem::path(win_dir) / L"Fonts";

    auto try_load_path = [&](const std::filesystem::path& full, float px, const ImFontConfig* cfg) -> ImFont* {
        std::error_code ec;
        if (!std::filesystem::exists(full, ec)) return nullptr;
        const std::string utf8 = paths::to_utf8(full);
        return io.Fonts->AddFontFromFileTTF(utf8.c_str(), px, cfg, kGlyphRanges);
    };

    auto make_cfg = []() {
        ImFontConfig cfg{};
        // Horizontal 2x oversampling + vertical 1x + PixelSnapH produces razor-sharp stems with zero vertical blur
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.PixelSnapH = true;
        cfg.RasterizerMultiply = 1.08f;
        return cfg;
    };

    // Bake at exact rounded pixel sizes matching draw() so glyphs never upscale/downscale blurrily
    const float px_brand   = std::max(16.0f, std::round(25.0f * dpi));
    const float px_section = std::max(14.0f, std::round(19.0f * dpi));
    const float px_sans    = std::max(12.0f, std::round(16.0f * dpi));
    const float px_mono    = std::max(11.0f, std::round(14.0f * dpi));

    ImFontConfig sans_cfg = make_cfg();
    out_sans = try_load_path(bundled_dir / L"Barlow-Medium.ttf", px_sans, &sans_cfg);
    if (!out_sans) out_sans = try_load_path(bundled_dir / L"Barlow-SemiBold.ttf", px_sans, &sans_cfg);
    if (!out_sans) out_sans = try_load_path(win_fonts_dir / L"segoeui.ttf", px_sans, &sans_cfg);
    if (!out_sans) out_sans = io.Fonts->AddFontDefault();

    ImFontConfig title_cfg = make_cfg();
    title_cfg.RasterizerMultiply = 1.12f;
    out_title = try_load_path(bundled_dir / L"BarlowCondensed-ExtraBold.ttf", px_brand, &title_cfg);
    if (!out_title) out_title = try_load_path(bundled_dir / L"BarlowCondensed-Bold.ttf", px_brand, &title_cfg);
    if (!out_title) out_title = try_load_path(win_fonts_dir / L"segoeuib.ttf", px_brand, &title_cfg);
    if (!out_title) out_title = try_load_path(win_fonts_dir / L"bahnschrift.ttf", px_brand, &title_cfg);
    if (!out_title) out_title = out_sans;

    ImFontConfig sec_cfg = make_cfg();
    sec_cfg.RasterizerMultiply = 1.10f;
    out_section = try_load_path(bundled_dir / L"BarlowCondensed-Bold.ttf", px_section, &sec_cfg);
    if (!out_section) out_section = try_load_path(bundled_dir / L"Barlow-SemiBold.ttf", px_section, &sec_cfg);
    if (!out_section) out_section = try_load_path(win_fonts_dir / L"segoeuib.ttf", px_section, &sec_cfg);
    if (!out_section) out_section = out_title;

    ImFontConfig mono_cfg = make_cfg();
    out_mono = try_load_path(bundled_dir / L"IBMPlexMono-Medium.ttf", px_mono, &mono_cfg);
    if (!out_mono) out_mono = try_load_path(win_fonts_dir / L"CascadiaMono.ttf", px_mono, &mono_cfg);
    if (!out_mono) out_mono = try_load_path(win_fonts_dir / L"consola.ttf", px_mono, &mono_cfg);
    if (!out_mono) out_mono = out_sans;

    io.Fonts->Build();
}
} // namespace

Dx12Overlay::~Dx12Overlay() {
    shutdown();
}

HdrOutputMode Dx12Overlay::resolved_hdr_mode() const noexcept {
    if (cfg_.hdr_mode != HdrOutputMode::Auto) return cfg_.hdr_mode;
    if (swapchain_format_ == DXGI_FORMAT_R10G10B10A2_UNORM) return HdrOutputMode::Hdr10Pq;
    if (swapchain_format_ == DXGI_FORMAT_R16G16B16A16_FLOAT) return HdrOutputMode::ScRgb;
    return HdrOutputMode::Sdr;
}

bool Dx12Overlay::attach(IDXGISwapChain3* sc3, ID3D12CommandQueue* direct_queue) {
    if (!sc3 || !direct_queue) return false;
    if (direct_queue->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT) return false;

    ID3D12Device* dev = nullptr;
    if (FAILED(sc3->GetDevice(IID_PPV_ARGS(&dev))) || !dev) return false;

    // Confirm queue belongs to the same D3D12 device
    ID3D12Device* qdev = nullptr;
    if (FAILED(direct_queue->GetDevice(IID_PPV_ARGS(&qdev))) || qdev != dev) {
        if (qdev) qdev->Release();
        dev->Release();
        return false;
    }
    qdev->Release();

    DXGI_SWAP_CHAIN_DESC sc_desc{};
    if (FAILED(sc3->GetDesc(&sc_desc))) {
        dev->Release();
        return false;
    }

    device_ = dev; // transfer ref
    queue_ = direct_queue;
    queue_->AddRef();
    swap_chain_ = sc3;
    swap_chain_->AddRef();
    hwnd_ = sc_desc.OutputWindow;
    swapchain_format_ = sc_desc.BufferDesc.Format;
    width_ = sc_desc.BufferDesc.Width;
    height_ = sc_desc.BufferDesc.Height;
    buffer_count_ = sc_desc.BufferCount;

    D3D12_DESCRIPTOR_HEAP_DESC rtv_desc{};
    rtv_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtv_desc.NumDescriptors = buffer_count_;
    rtv_desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    if (FAILED(device_->CreateDescriptorHeap(&rtv_desc, IID_PPV_ARGS(&rtv_heap_)))) {
        shutdown();
        return false;
    }
    rtv_stride_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    frame_ctxs_.resize(buffer_count_);
    for (uint32_t i = 0; i < buffer_count_; ++i) {
        if (FAILED(device_->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frame_ctxs_[i].cmd_alloc)))) {
            shutdown();
            return false;
        }
    }

    if (FAILED(device_->CreateCommandList(
            0, D3D12_COMMAND_LIST_TYPE_DIRECT, frame_ctxs_[0].cmd_alloc, nullptr, IID_PPV_ARGS(&cmd_list_)))) {
        shutdown();
        return false;
    }
    cmd_list_->Close();

    if (FAILED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)))) {
        shutdown();
        return false;
    }
    fence_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    if (!create_backbuffer_rtvs()) {
        shutdown();
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;

    ImGui_ImplWin32_Init(hwnd_);
    baked_dpi_ = compute_target_dpi(height_, cfg_.ui_scale);
    build_linear_fonts(baked_dpi_, font_sans_, font_mono_, font_title_, font_section_);
    imgui_initialized_ = true;

    if (!renderer_.init(device_, swapchain_format_, buffer_count_) ||
        !renderer_.upload_fonts_texture(queue_)) {
        shutdown();
        return false;
    }

    attached_ = true;
    NVI_LOG_INFO("Dx12Overlay attached (%ux%u, buffers=%u, fmt=%u, hdr=%d)",
                 width_, height_, buffer_count_, static_cast<unsigned>(swapchain_format_),
                 static_cast<int>(resolved_hdr_mode()));
    return true;
}

bool Dx12Overlay::create_backbuffer_rtvs() {
    if (!swap_chain_ || !device_ || !rtv_heap_) return false;
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swap_chain_->GetDesc(&desc))) return false;
    swapchain_format_ = desc.BufferDesc.Format;
    width_ = desc.BufferDesc.Width;
    height_ = desc.BufferDesc.Height;

    D3D12_CPU_DESCRIPTOR_HANDLE handle = rtv_heap_->GetCPUDescriptorHandleForHeapStart();
    for (uint32_t i = 0; i < buffer_count_; ++i) {
        if (FAILED(swap_chain_->GetBuffer(i, IID_PPV_ARGS(&frame_ctxs_[i].backbuffer)))) {
            return false;
        }
        frame_ctxs_[i].rtv = handle;
        device_->CreateRenderTargetView(frame_ctxs_[i].backbuffer, nullptr, handle);
        handle.ptr += rtv_stride_;
    }
    return true;
}

void Dx12Overlay::release_backbuffers() {
    for (auto& fc : frame_ctxs_) {
        safe_release(fc.backbuffer);
    }
}

void Dx12Overlay::wait_gpu_idle() {
    if (!queue_ || !fence_ || !fence_event_) return;
    const uint64_t val = next_fence_val_++;
    if (SUCCEEDED(queue_->Signal(fence_, val)) && fence_->GetCompletedValue() < val) {
        fence_->SetEventOnCompletion(val, fence_event_);
        WaitForSingleObject(fence_event_, 3000);
    }
}

void Dx12Overlay::before_resize() {
    if (!attached_) return;
    wait_gpu_idle();
    release_backbuffers();
}

void Dx12Overlay::after_resize(IDXGISwapChain* swap_chain) {
    if (!attached_ || !swap_chain) return;
    IDXGISwapChain3* sc3 = nullptr;
    if (SUCCEEDED(swap_chain->QueryInterface(IID_PPV_ARGS(&sc3)))) {
        if (sc3 == swap_chain_) {
            create_backbuffer_rtvs();
        }
        sc3->Release();
    }
}

void Dx12Overlay::on_present(
    IDXGISwapChain* swap_chain,
    ID3D12CommandQueue* direct_queue,
    const ShouldDrawFn& should_draw,
    const UiDrawFn& draw_ui) {
    if (!swap_chain || !direct_queue) return;

    if (!attached_) {
        IDXGISwapChain3* sc3 = nullptr;
        if (FAILED(swap_chain->QueryInterface(IID_PPV_ARGS(&sc3))) || !sc3) return;
        const bool ok = attach(sc3, direct_queue);
        sc3->Release();
        if (!ok) return;
    }

    // Zero Idle Cost: do not touch ImGui or D3D12 command lists when nothing is visible
    if (should_draw && !should_draw()) {
        return;
    }

    const float target_dpi = compute_target_dpi(height_, cfg_.ui_scale);
    if (std::fabs(target_dpi - baked_dpi_) > 0.04f) {
        wait_gpu_idle();
        baked_dpi_ = target_dpi;
        build_linear_fonts(baked_dpi_, font_sans_, font_mono_, font_title_, font_section_);
        renderer_.upload_fonts_texture(queue_);
    }

    const uint32_t bb_idx = swap_chain_->GetCurrentBackBufferIndex();
    if (bb_idx >= frame_ctxs_.size()) return;
    FrameContext& fc = frame_ctxs_[bb_idx];
    if (!fc.backbuffer || !fc.cmd_alloc) return;

    if (fc.fence_val != 0 && fence_->GetCompletedValue() < fc.fence_val) {
        fence_->SetEventOnCompletion(fc.fence_val, fence_event_);
        WaitForSingleObject(fence_event_, 2000);
    }

    ImGui_ImplWin32_NewFrame();
    {
        // Keep ImGui DisplaySize locked to the real DX12 swapchain backbuffer so DPI scaling never clips bottom-right HUD/toasts.
        ImGuiIO& io = ImGui::GetIO();
        if (io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f &&
            (static_cast<uint32_t>(io.DisplaySize.x) != width_ ||
             static_cast<uint32_t>(io.DisplaySize.y) != height_)) {
            if (io.MousePos.x != -FLT_MAX && io.MousePos.y != -FLT_MAX) {
                io.MousePos.x *= static_cast<float>(width_) / io.DisplaySize.x;
                io.MousePos.y *= static_cast<float>(height_) / io.DisplaySize.y;
            }
        }
        io.DisplaySize = ImVec2(static_cast<float>(width_), static_cast<float>(height_));
        io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    }
    ImGui::NewFrame();

    if (draw_ui) {
        draw_ui(width_, height_, cfg_.ui_scale, cfg_.ultrawide_full_edge);
    }

    ImGui::Render();
    ImDrawData* dd = ImGui::GetDrawData();
    if (!dd || dd->TotalVtxCount <= 0) {
        return;
    }

    if (FAILED(fc.cmd_alloc->Reset())) return;
    if (FAILED(cmd_list_->Reset(fc.cmd_alloc, nullptr))) return;

    D3D12_RESOURCE_BARRIER to_rt{};
    to_rt.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    to_rt.Transition.pResource = fc.backbuffer;
    to_rt.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    to_rt.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    to_rt.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    cmd_list_->ResourceBarrier(1, &to_rt);

    cmd_list_->OMSetRenderTargets(1, &fc.rtv, FALSE, nullptr);
    renderer_.render_draw_data(
        dd, cmd_list_, bb_idx, swapchain_format_, resolved_hdr_mode(), cfg_.paper_white_nits);

    D3D12_RESOURCE_BARRIER to_present = to_rt;
    to_present.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    to_present.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    cmd_list_->ResourceBarrier(1, &to_present);

    if (SUCCEEDED(cmd_list_->Close())) {
        ID3D12CommandList* lists[] = {cmd_list_};
        queue_->ExecuteCommandLists(1, lists);
        fc.fence_val = next_fence_val_++;
        queue_->Signal(fence_, fc.fence_val);
    }
}

void Dx12Overlay::shutdown() {
    if (attached_) {
        wait_gpu_idle();
    }
    renderer_.shutdown();
    if (imgui_initialized_) {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        imgui_initialized_ = false;
    }
    release_backbuffers();
    for (auto& fc : frame_ctxs_) {
        safe_release(fc.cmd_alloc);
    }
    frame_ctxs_.clear();
    safe_release(cmd_list_);
    safe_release(fence_);
    if (fence_event_) {
        CloseHandle(fence_event_);
        fence_event_ = nullptr;
    }
    safe_release(rtv_heap_);
    safe_release(swap_chain_);
    safe_release(queue_);
    safe_release(device_);
    attached_ = false;
}

} // namespace nvi::render
