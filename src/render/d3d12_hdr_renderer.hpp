// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "render/hdr_math.hpp"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

struct ImDrawData;

namespace nvi::render {

class D3D12HdrRenderer {
public:
    ~D3D12HdrRenderer();

    bool init(ID3D12Device* device, DXGI_FORMAT rtv_format, uint32_t num_frames_in_flight);
    void shutdown();

    bool upload_fonts_texture(ID3D12CommandQueue* queue);
    void invalidate_device_objects();

    void render_draw_data(
        ImDrawData* draw_data,
        ID3D12GraphicsCommandList* cmd_list,
        uint32_t frame_index,
        DXGI_FORMAT rtv_format,
        HdrOutputMode resolved_mode,
        float paper_white_nits);

    [[nodiscard]] bool is_initialized() const noexcept { return device_ != nullptr; }
    [[nodiscard]] bool fonts_uploaded() const noexcept { return font_texture_ != nullptr; }

private:
    struct FrameBuffers {
        ID3D12Resource* vb = nullptr;
        ID3D12Resource* ib = nullptr;
        int vb_capacity = 0;
        int ib_capacity = 0;
    };

    bool create_root_signature_and_shaders();
    ID3D12PipelineState* get_or_create_pso(DXGI_FORMAT rtv_format);
    void release_frame_buffers();

    ID3D12Device* device_ = nullptr;
    ID3D12RootSignature* root_sig_ = nullptr;
    ID3DBlob* vs_blob_ = nullptr;
    ID3DBlob* ps_blob_ = nullptr;
    std::unordered_map<uint32_t, ID3D12PipelineState*> pso_cache_;

    ID3D12DescriptorHeap* srv_heap_ = nullptr;
    ID3D12Resource* font_texture_ = nullptr;
    std::vector<FrameBuffers> frames_;
};

} // namespace nvi::render
