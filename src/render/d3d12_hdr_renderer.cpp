// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "render/d3d12_hdr_renderer.hpp"
#include "common/logger.hpp"
#include <imgui.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <cstring>

namespace nvi::render {

namespace {
constexpr char kVertexShaderSrc[] = R"(
cbuffer Constants : register(b0) {
    float4x4 ProjectionMatrix;
    uint     ColorMode;
    float    PaperWhiteNits;
    float2   _Pad;
};
struct VS_INPUT {
    float2 pos : POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};
struct PS_INPUT {
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};
PS_INPUT main(VS_INPUT input) {
    PS_INPUT output;
    output.pos = mul(ProjectionMatrix, float4(input.pos.xy, 0.0f, 1.0f));
    output.col = input.col;
    output.uv  = input.uv;
    return output;
}
)";

// ColorMode: 0 = SDR (sRGB pass-through), 1 = HDR10 ST.2084 PQ (Rec.2020), 2 = scRGB Linear (80-nit unit)
constexpr char kPixelShaderSrc[] = R"(
cbuffer Constants : register(b0) {
    float4x4 ProjectionMatrix;
    uint     ColorMode;
    float    PaperWhiteNits;
    float2   _Pad;
};
struct PS_INPUT {
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};
SamplerState sampler0 : register(s0);
Texture2D texture0 : register(t0);

float3 SrgbToLinear(float3 c) {
    float3 s = saturate(c);
    float3 low = s / 12.92f;
    float3 high = pow((s + 0.055f) / 1.055f, 2.4f);
    return lerp(low, high, step(0.04045f, s));
}

float3 Rec709ToRec2020(float3 rgb) {
    float3 outColor;
    outColor.r = 0.6274040f * rgb.r + 0.3292820f * rgb.g + 0.0433136f * rgb.b;
    outColor.g = 0.0690970f * rgb.r + 0.9195400f * rgb.g + 0.0113612f * rgb.b;
    outColor.b = 0.0163916f * rgb.r + 0.0880132f * rgb.g + 0.8955950f * rgb.b;
    return outColor;
}

float3 LinearToST2084(float3 L) {
    static const float m1 = 0.1593017578125f;
    static const float m2 = 78.84375f;
    static const float c1 = 0.8359375f;
    static const float c2 = 18.8515625f;
    static const float c3 = 18.6875f;
    float3 clamped = max(L, 0.0f);
    float3 Ym = pow(clamped, m1);
    float3 pq = pow((c1 + c2 * Ym) / (1.0f + c3 * Ym), m2);
    return lerp(0.0f, pq, step(1e-7f, clamped));
}

float4 main(PS_INPUT input) : SV_Target {
    float4 col = input.col * texture0.Sample(sampler0, input.uv);
    if (ColorMode == 1u) {
        float3 lin709 = SrgbToLinear(col.rgb);
        float3 lin2020 = Rec709ToRec2020(lin709);
        float scale = clamp(PaperWhiteNits, 80.0f, 1000.0f) / 10000.0f;
        col.rgb = LinearToST2084(lin2020 * scale);
    } else if (ColorMode == 2u) {
        float3 lin709 = SrgbToLinear(col.rgb);
        float scale = clamp(PaperWhiteNits, 80.0f, 1000.0f) / 80.0f;
        col.rgb = lin709 * scale;
    }
    return col;
}
)";

struct alignas(16) RootConstants {
    float mvp[4][4];
    uint32_t color_mode;
    float paper_white_nits;
    float pad[2];
};

template <typename T>
void safe_release(T*& p) noexcept {
    if (p) {
        p->Release();
        p = nullptr;
    }
}
} // namespace

D3D12HdrRenderer::~D3D12HdrRenderer() {
    shutdown();
}

bool D3D12HdrRenderer::init(ID3D12Device* device, DXGI_FORMAT rtv_format, uint32_t num_frames_in_flight) {
    if (!device || num_frames_in_flight == 0) return false;
    shutdown();
    device_ = device;
    device_->AddRef();

    frames_.resize(num_frames_in_flight);

    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = 1;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&srv_heap_)))) {
        NVI_LOG_ERROR("D3D12HdrRenderer: CreateDescriptorHeap failed");
        shutdown();
        return false;
    }

    if (!create_root_signature_and_shaders()) {
        shutdown();
        return false;
    }
    if (!get_or_create_pso(rtv_format)) {
        shutdown();
        return false;
    }
    return true;
}

void D3D12HdrRenderer::shutdown() {
    invalidate_device_objects();
    safe_release(device_);
    frames_.clear();
}

void D3D12HdrRenderer::invalidate_device_objects() {
    release_frame_buffers();
    for (auto& [_, pso] : pso_cache_) {
        if (pso) pso->Release();
    }
    pso_cache_.clear();
    safe_release(font_texture_);
    safe_release(srv_heap_);
    safe_release(ps_blob_);
    safe_release(vs_blob_);
    safe_release(root_sig_);
}

void D3D12HdrRenderer::release_frame_buffers() {
    for (auto& fb : frames_) {
        safe_release(fb.vb);
        safe_release(fb.ib);
        fb.vb_capacity = 0;
        fb.ib_capacity = 0;
    }
}

bool D3D12HdrRenderer::create_root_signature_and_shaders() {
    D3D12_DESCRIPTOR_RANGE desc_range{};
    desc_range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    desc_range.NumDescriptors = 1;
    desc_range.BaseShaderRegister = 0;
    desc_range.RegisterSpace = 0;
    desc_range.OffsetInDescriptorsFromTableStart = 0;

    D3D12_ROOT_PARAMETER params[2]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[0].Constants.ShaderRegister = 0;
    params[0].Constants.RegisterSpace = 0;
    params[0].Constants.Num32BitValues = sizeof(RootConstants) / 4;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[1].DescriptorTable.NumDescriptorRanges = 1;
    params[1].DescriptorTable.pDescriptorRanges = &desc_range;
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC rs_desc{};
    rs_desc.NumParameters = 2;
    rs_desc.pParameters = params;
    rs_desc.NumStaticSamplers = 1;
    rs_desc.pStaticSamplers = &sampler;
    rs_desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
                    D3D12_ROOT_SIGNATURE_FLAG_DENY_HULL_SHADER_ROOT_ACCESS |
                    D3D12_ROOT_SIGNATURE_FLAG_DENY_DOMAIN_SHADER_ROOT_ACCESS |
                    D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS;

    ID3DBlob* sig_blob = nullptr;
    ID3DBlob* err_blob = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rs_desc, D3D_ROOT_SIGNATURE_VERSION_1, &sig_blob, &err_blob);
    if (FAILED(hr)) {
        if (err_blob) {
            NVI_LOG_ERROR("D3D12HdrRenderer: RootSignature serialize error: %s",
                          static_cast<const char*>(err_blob->GetBufferPointer()));
            err_blob->Release();
        }
        return false;
    }
    safe_release(err_blob);

    hr = device_->CreateRootSignature(0, sig_blob->GetBufferPointer(), sig_blob->GetBufferSize(), IID_PPV_ARGS(&root_sig_));
    sig_blob->Release();
    if (FAILED(hr)) return false;

    hr = D3DCompile(kVertexShaderSrc, sizeof(kVertexShaderSrc) - 1, "nvi_vs", nullptr, nullptr,
                    "main", "vs_5_0", 0, 0, &vs_blob_, &err_blob);
    if (FAILED(hr)) {
        if (err_blob) {
            NVI_LOG_ERROR("D3D12HdrRenderer: VS compile error: %s",
                          static_cast<const char*>(err_blob->GetBufferPointer()));
            err_blob->Release();
        }
        return false;
    }
    safe_release(err_blob);

    hr = D3DCompile(kPixelShaderSrc, sizeof(kPixelShaderSrc) - 1, "nvi_ps", nullptr, nullptr,
                    "main", "ps_5_0", 0, 0, &ps_blob_, &err_blob);
    if (FAILED(hr)) {
        if (err_blob) {
            NVI_LOG_ERROR("D3D12HdrRenderer: PS compile error: %s",
                          static_cast<const char*>(err_blob->GetBufferPointer()));
            err_blob->Release();
        }
        return false;
    }
    safe_release(err_blob);
    return true;
}

ID3D12PipelineState* D3D12HdrRenderer::get_or_create_pso(DXGI_FORMAT rtv_format) {
    const uint32_t key = static_cast<uint32_t>(rtv_format);
    if (auto it = pso_cache_.find(key); it != pso_cache_.end()) {
        return it->second;
    }
    if (!device_ || !root_sig_ || !vs_blob_ || !ps_blob_) return nullptr;

    D3D12_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,   0, offsetof(ImDrawVert, pos), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,   0, offsetof(ImDrawVert, uv),  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(ImDrawVert, col), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc{};
    pso_desc.pRootSignature = root_sig_;
    pso_desc.VS = {vs_blob_->GetBufferPointer(), vs_blob_->GetBufferSize()};
    pso_desc.PS = {ps_blob_->GetBufferPointer(), ps_blob_->GetBufferSize()};
    pso_desc.InputLayout = {layout, 3};
    pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso_desc.NumRenderTargets = 1;
    pso_desc.RTVFormats[0] = rtv_format;
    pso_desc.SampleDesc.Count = 1;
    pso_desc.SampleMask = UINT_MAX;

    pso_desc.BlendState.RenderTarget[0].BlendEnable = TRUE;
    pso_desc.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
    pso_desc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    pso_desc.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    pso_desc.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
    pso_desc.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    pso_desc.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    pso_desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    pso_desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso_desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso_desc.RasterizerState.DepthClipEnable = TRUE;

    pso_desc.DepthStencilState.DepthEnable = FALSE;
    pso_desc.DepthStencilState.StencilEnable = FALSE;

    ID3D12PipelineState* pso = nullptr;
    if (FAILED(device_->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&pso)))) {
        NVI_LOG_ERROR("D3D12HdrRenderer: CreateGraphicsPipelineState failed for format %u", key);
        return nullptr;
    }
    pso_cache_[key] = pso;
    return pso;
}

bool D3D12HdrRenderer::upload_fonts_texture(ID3D12CommandQueue* queue) {
    if (!device_ || !queue || !srv_heap_) return false;
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    if (!pixels || width <= 0 || height <= 0) return false;

    safe_release(font_texture_);

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC tex_desc{};
    tex_desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    tex_desc.Width = static_cast<UINT64>(width);
    tex_desc.Height = static_cast<UINT>(height);
    tex_desc.DepthOrArraySize = 1;
    tex_desc.MipLevels = 1;
    tex_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    tex_desc.SampleDesc.Count = 1;

    if (FAILED(device_->CreateCommittedResource(
            &hp, D3D12_HEAP_FLAG_NONE, &tex_desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&font_texture_)))) {
        return false;
    }

    const UINT upload_pitch = (static_cast<UINT>(width) * 4u + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u) &
                              ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u);
    const UINT upload_size = static_cast<UINT>(height) * upload_pitch;

    D3D12_HEAP_PROPERTIES up_hp{};
    up_hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC up_desc{};
    up_desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    up_desc.Width = upload_size;
    up_desc.Height = 1;
    up_desc.DepthOrArraySize = 1;
    up_desc.MipLevels = 1;
    up_desc.SampleDesc.Count = 1;
    up_desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    ID3D12Resource* upload_buf = nullptr;
    if (FAILED(device_->CreateCommittedResource(
            &up_hp, D3D12_HEAP_FLAG_NONE, &up_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload_buf)))) {
        safe_release(font_texture_);
        return false;
    }

    uint8_t* mapped = nullptr;
    D3D12_RANGE rr{0, 0};
    if (SUCCEEDED(upload_buf->Map(0, &rr, reinterpret_cast<void**>(&mapped)))) {
        for (int y = 0; y < height; ++y) {
            std::memcpy(mapped + static_cast<size_t>(y) * upload_pitch,
                        pixels + static_cast<size_t>(y) * static_cast<size_t>(width) * 4u,
                        static_cast<size_t>(width) * 4u);
        }
        upload_buf->Unmap(0, nullptr);
    }

    ID3D12CommandAllocator* alloc = nullptr;
    ID3D12GraphicsCommandList* cmd = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    bool ok = false;
    if (ev &&
        SUCCEEDED(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc))) &&
        SUCCEEDED(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, nullptr, IID_PPV_ARGS(&cmd))) &&
        SUCCEEDED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {

        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = font_texture_;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = 0;

        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = upload_buf;
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        src.PlacedFootprint.Footprint.Width = static_cast<UINT>(width);
        src.PlacedFootprint.Footprint.Height = static_cast<UINT>(height);
        src.PlacedFootprint.Footprint.Depth = 1;
        src.PlacedFootprint.Footprint.RowPitch = upload_pitch;

        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = font_texture_;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &barrier);

        if (SUCCEEDED(cmd->Close())) {
            ID3D12CommandList* lists[] = {cmd};
            queue->ExecuteCommandLists(1, lists);
            if (SUCCEEDED(queue->Signal(fence, 1)) && fence->GetCompletedValue() < 1) {
                fence->SetEventOnCompletion(1, ev);
                WaitForSingleObject(ev, 5000);
            }
            ok = true;
        }
    }

    if (ev) CloseHandle(ev);
    safe_release(fence);
    safe_release(cmd);
    safe_release(alloc);
    safe_release(upload_buf);

    if (!ok) {
        safe_release(font_texture_);
        return false;
    }

    D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc{};
    srv_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srv_desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv_desc.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(font_texture_, &srv_desc, srv_heap_->GetCPUDescriptorHandleForHeapStart());
    io.Fonts->SetTexID(static_cast<ImTextureID>(srv_heap_->GetGPUDescriptorHandleForHeapStart().ptr));
    return true;
}

void D3D12HdrRenderer::render_draw_data(
    ImDrawData* draw_data,
    ID3D12GraphicsCommandList* cmd_list,
    uint32_t frame_index,
    DXGI_FORMAT rtv_format,
    HdrOutputMode resolved_mode,
    float paper_white_nits) {
    if (!draw_data || draw_data->DisplaySize.x <= 0.0f || draw_data->DisplaySize.y <= 0.0f || draw_data->TotalVtxCount <= 0) {
        return;
    }
    if (!device_ || !cmd_list || frame_index >= frames_.size()) return;

    ID3D12PipelineState* pso = get_or_create_pso(rtv_format);
    if (!pso) return;

    FrameBuffers& fb = frames_[frame_index];
    auto ensure_buf = [&](ID3D12Resource*& res, int& cap, int needed, int stride) -> bool {
        if (res && cap >= needed) return true;
        safe_release(res);
        cap = needed + 4096;
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = static_cast<UINT64>(cap) * static_cast<UINT64>(stride);
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return SUCCEEDED(device_->CreateCommittedResource(
            &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&res)));
    };

    if (!ensure_buf(fb.vb, fb.vb_capacity, draw_data->TotalVtxCount, sizeof(ImDrawVert)) ||
        !ensure_buf(fb.ib, fb.ib_capacity, draw_data->TotalIdxCount, sizeof(ImDrawIdx))) {
        return;
    }

    ImDrawVert* vtx_dst = nullptr;
    ImDrawIdx* idx_dst = nullptr;
    D3D12_RANGE rr{0, 0};
    if (FAILED(fb.vb->Map(0, &rr, reinterpret_cast<void**>(&vtx_dst))) ||
        FAILED(fb.ib->Map(0, &rr, reinterpret_cast<void**>(&idx_dst)))) {
        return;
    }

    for (int n = 0; n < draw_data->CmdListsCount; ++n) {
        const ImDrawList* list = draw_data->CmdLists[n];
        std::memcpy(vtx_dst, list->VtxBuffer.Data, static_cast<size_t>(list->VtxBuffer.Size) * sizeof(ImDrawVert));
        std::memcpy(idx_dst, list->IdxBuffer.Data, static_cast<size_t>(list->IdxBuffer.Size) * sizeof(ImDrawIdx));
        vtx_dst += list->VtxBuffer.Size;
        idx_dst += list->IdxBuffer.Size;
    }
    fb.vb->Unmap(0, nullptr);
    fb.ib->Unmap(0, nullptr);

    const float L = draw_data->DisplayPos.x;
    const float R = draw_data->DisplayPos.x + draw_data->DisplaySize.x;
    const float T = draw_data->DisplayPos.y;
    const float B = draw_data->DisplayPos.y + draw_data->DisplaySize.y;

    RootConstants rc{};
    const float mvp[4][4] = {
        { 2.0f / (R - L),    0.0f,              0.0f, 0.0f },
        { 0.0f,              2.0f / (T - B),    0.0f, 0.0f },
        { 0.0f,              0.0f,              0.5f, 0.0f },
        { (R + L) / (L - R), (T + B) / (B - T), 0.5f, 1.0f }
    };
    std::memcpy(rc.mvp, mvp, sizeof(mvp));
    rc.color_mode = (resolved_mode == HdrOutputMode::Hdr10Pq) ? 1u
                  : (resolved_mode == HdrOutputMode::ScRgb)   ? 2u : 0u;
    rc.paper_white_nits = paper_white_nits;

    D3D12_VIEWPORT vp{
        0.0f, 0.0f,
        draw_data->DisplaySize.x * draw_data->FramebufferScale.x,
        draw_data->DisplaySize.y * draw_data->FramebufferScale.y,
        0.0f, 1.0f
    };
    cmd_list->RSSetViewports(1, &vp);

    D3D12_VERTEX_BUFFER_VIEW vbv{
        fb.vb->GetGPUVirtualAddress(),
        static_cast<UINT>(draw_data->TotalVtxCount) * sizeof(ImDrawVert),
        sizeof(ImDrawVert)
    };
    D3D12_INDEX_BUFFER_VIEW ibv{
        fb.ib->GetGPUVirtualAddress(),
        static_cast<UINT>(draw_data->TotalIdxCount) * sizeof(ImDrawIdx),
        sizeof(ImDrawIdx) == 2 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT
    };

    cmd_list->SetDescriptorHeaps(1, &srv_heap_);
    cmd_list->SetGraphicsRootSignature(root_sig_);
    cmd_list->SetPipelineState(pso);
    cmd_list->SetGraphicsRoot32BitConstants(0, sizeof(RootConstants) / 4, &rc, 0);
    cmd_list->IASetVertexBuffers(0, 1, &vbv);
    cmd_list->IASetIndexBuffer(&ibv);
    cmd_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    const float blend[4] = {0.f, 0.f, 0.f, 0.f};
    cmd_list->OMSetBlendFactor(blend);

    int vtx_offset = 0;
    int idx_offset = 0;
    const ImVec2 clip_off = draw_data->DisplayPos;
    const ImVec2 clip_scale = draw_data->FramebufferScale;

    for (int n = 0; n < draw_data->CmdListsCount; ++n) {
        const ImDrawList* list = draw_data->CmdLists[n];
        for (int cmd_i = 0; cmd_i < list->CmdBuffer.Size; ++cmd_i) {
            const ImDrawCmd& pcmd = list->CmdBuffer[cmd_i];
            if (pcmd.UserCallback) {
                pcmd.UserCallback(list, &pcmd);
                continue;
            }
            const float x1 = std::max(0.0f, (pcmd.ClipRect.x - clip_off.x) * clip_scale.x);
            const float y1 = std::max(0.0f, (pcmd.ClipRect.y - clip_off.y) * clip_scale.y);
            const float x2 = std::max(x1, (pcmd.ClipRect.z - clip_off.x) * clip_scale.x);
            const float y2 = std::max(y1, (pcmd.ClipRect.w - clip_off.y) * clip_scale.y);
            D3D12_RECT scissor{
                static_cast<LONG>(x1), static_cast<LONG>(y1),
                static_cast<LONG>(x2), static_cast<LONG>(y2)
            };
            cmd_list->RSSetScissorRects(1, &scissor);

            D3D12_GPU_DESCRIPTOR_HANDLE tex_handle{};
            tex_handle.ptr = static_cast<UINT64>(pcmd.GetTexID());
            if (tex_handle.ptr == 0) {
                tex_handle = srv_heap_->GetGPUDescriptorHandleForHeapStart();
            }
            cmd_list->SetGraphicsRootDescriptorTable(1, tex_handle);
            cmd_list->DrawIndexedInstanced(
                pcmd.ElemCount, 1,
                static_cast<UINT>(pcmd.IdxOffset + idx_offset),
                static_cast<INT>(pcmd.VtxOffset + vtx_offset), 0);
        }
        vtx_offset += list->VtxBuffer.Size;
        idx_offset += list->IdxBuffer.Size;
    }
}

} // namespace nvi::render
