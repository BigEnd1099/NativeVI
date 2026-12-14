// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "render/d3d12_hdr_renderer.hpp"
#include "render/hdr_math.hpp"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdint>
#include <functional>
#include <vector>

struct ImFont;

namespace nvi::render {

struct OverlayDisplayConfig {
    HdrOutputMode hdr_mode = HdrOutputMode::Auto;
    float paper_white_nits = 203.0f;
    float ui_scale = 1.0f;
    bool ultrawide_full_edge = false;
};

class Dx12Overlay {
public:
    using UiDrawFn = std::function<void(uint32_t width, uint32_t height, float scale, bool ultrawide_full_edge)>;
    using ShouldDrawFn = std::function<bool()>;

    ~Dx12Overlay();

    void set_display_config(const OverlayDisplayConfig& cfg) noexcept { cfg_ = cfg; }
    [[nodiscard]] const OverlayDisplayConfig& display_config() const noexcept { return cfg_; }

    void on_present(
        IDXGISwapChain* swap_chain,
        ID3D12CommandQueue* direct_queue,
        const ShouldDrawFn& should_draw,
        const UiDrawFn& draw_ui);

    void before_resize();
    void after_resize(IDXGISwapChain* swap_chain);
    void shutdown();

    [[nodiscard]] bool is_attached() const noexcept { return attached_; }
    [[nodiscard]] DXGI_FORMAT detected_format() const noexcept { return swapchain_format_; }
    [[nodiscard]] HdrOutputMode resolved_hdr_mode() const noexcept;
    [[nodiscard]] uint32_t width() const noexcept { return width_; }
    [[nodiscard]] uint32_t height() const noexcept { return height_; }
    [[nodiscard]] ImFont* font_sans() const noexcept { return font_sans_; }
    [[nodiscard]] ImFont* font_mono() const noexcept { return font_mono_; }
    [[nodiscard]] ImFont* font_title() const noexcept { return font_title_; }
    [[nodiscard]] ImFont* font_section() const noexcept { return font_section_; }

private:
    bool attach(IDXGISwapChain3* sc3, ID3D12CommandQueue* direct_queue);
    bool create_backbuffer_rtvs();
    void release_backbuffers();
    void wait_gpu_idle();

    OverlayDisplayConfig cfg_{};
    bool attached_ = false;
    bool imgui_initialized_ = false;

    IDXGISwapChain3* swap_chain_ = nullptr;
    ID3D12Device* device_ = nullptr;
    ID3D12CommandQueue* queue_ = nullptr;
    HWND hwnd_ = nullptr;

    DXGI_FORMAT swapchain_format_ = DXGI_FORMAT_R8G8B8A8_UNORM;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint32_t buffer_count_ = 0;

    ID3D12DescriptorHeap* rtv_heap_ = nullptr;
    UINT rtv_stride_ = 0;
    struct FrameContext {
        ID3D12CommandAllocator* cmd_alloc = nullptr;
        ID3D12Resource* backbuffer = nullptr;
        D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
        uint64_t fence_val = 0;
    };
    std::vector<FrameContext> frame_ctxs_;
    ID3D12GraphicsCommandList* cmd_list_ = nullptr;
    ID3D12Fence* fence_ = nullptr;
    HANDLE fence_event_ = nullptr;
    uint64_t next_fence_val_ = 1;

    ImFont* font_sans_ = nullptr;
    ImFont* font_mono_ = nullptr;
    ImFont* font_title_ = nullptr;
    ImFont* font_section_ = nullptr;
    float baked_dpi_ = 0.0f;
    D3D12HdrRenderer renderer_;
};

} // namespace nvi::render
