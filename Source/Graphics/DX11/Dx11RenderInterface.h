#pragma once

#include <d3d11_1.h>
#include <wincodec.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

#include "core/Array.h"
#include "core/Containers.h"
#include "core/MathTypes.h"
#include "core/Types/TypeManager.h"

#include "GraphicsResourceHandle.h"
#include "ShaderStage.h"

using BufferDesc = D3D11_BUFFER_DESC;
using SubresourceData = D3D11_SUBRESOURCE_DATA;
using SrvDesc = D3D11_SHADER_RESOURCE_VIEW_DESC;
using UavDesc = D3D11_UNORDERED_ACCESS_VIEW_DESC;
using DsvDesc = D3D11_DEPTH_STENCIL_VIEW_DESC;
using InputLayoutDesc = std::vector<D3D11_INPUT_ELEMENT_DESC>;
using SamplerStateDesc = D3D11_SAMPLER_DESC;
using RasterizerStateDesc = D3D11_RASTERIZER_DESC;
using BlendStateDesc = D3D11_BLEND_DESC;
using DepthStencilDesc = D3D11_DEPTH_STENCIL_DESC;
using Texture1DDesc = D3D11_TEXTURE1D_DESC;
using Texture2DDesc = D3D11_TEXTURE2D_DESC;
using Texture3DDesc = D3D11_TEXTURE3D_DESC;
using RtvDesc = D3D11_RENDER_TARGET_VIEW_DESC;
using SwapChainDesc = DXGI_SWAP_CHAIN_DESC;

struct Viewport
{
    Viewport() = default;

    Viewport(f32 x, f32 y, f32 width, f32 height)
      : x(x), y(y), width(width), height(height), min_z(0.0f), max_z(1.0f)
    {
    }

    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 width = 0.0f;
    f32 height = 0.0f;
    f32 min_z = 0.0f;
    f32 max_z = 1.0f;
};

template <typename T>
struct TRect
{
    T top_left_x;
    T top_left_y;
    T bottom_right_x;
    T bottom_right_y;
};

using Rect = TRect<u32>;
using RectF32 = TRect<f32>;

struct ComputeItem
{
    Array<GraphicsResourceHandle> srvs;
    Array<GraphicsResourceHandle> uavs;
    Array<GraphicsResourceHandle> cbs;

    ID3D11ComputeShader* shader = nullptr;

    uint32_t dispatch_x = 1;
    uint32_t dispatch_y = 1;
    uint32_t dispatch_z = 1;
};

namespace Graphics
{
class Renderer;
} // namespace Graphics

enum class PrimitiveTopology
{
    TriangleList,
    TriangleStrip,
    LineList,
    LineStrip
};

inline D3D11_PRIMITIVE_TOPOLOGY get_dx11_primitive_topology(PrimitiveTopology topology)
{
    switch (topology)
    {
        case PrimitiveTopology::TriangleList:
            return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        case PrimitiveTopology::TriangleStrip:
            return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
        case PrimitiveTopology::LineList:
            return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
        case PrimitiveTopology::LineStrip:
            return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
        default:
            FAILMSG("Unsupported primitive topology.");
            break;
    }

    return D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
}

struct Dx11RenderContext final
{
    inline void set_index_buffer(GraphicsResourceHandle const& buffer, DXGI_FORMAT format, uint32_t offset);
    inline void set_vertex_buffers(uint32_t start_slot, Span<GraphicsResourceHandle const> buffers, Span<UINT const> strides, Span<UINT const> offsets);
    inline void set_input_layout(GraphicsResourceHandle const& input_layout);
    inline void set_primitive_topology(PrimitiveTopology topology);

    inline void set_rasterizer_state(GraphicsResourceHandle rs);

    inline void set_viewports(Span<Viewport> viewports);
    inline void set_viewport(Viewport const& vp);
    inline void set_scissor_rects(Span<Rect> rects);

    inline void set_pixel_shader(ID3D11PixelShader* ps);
    inline void set_vertex_shader(ID3D11VertexShader* vs);

    inline void set_depth_stencil_state(GraphicsResourceHandle dss, uint32_t stencil_ref = 0);
    inline void set_blend_state(GraphicsResourceHandle bs, std::array<f32, 4> blend_factor = {}, uint32_t sample_mask = 0x0);

    inline void draw_indexed(uint32_t index_count, uint32_t index_offset, uint32_t vertex_offset);
    inline void draw(uint32_t vertex_count, uint32_t vertex_start_location);

    void clear_targets(GraphicsResourceHandle rtv, GraphicsResourceHandle dsv, float4 color, uint32_t clear_flags, f32 depth, uint8_t stencil);
    void set_target(GraphicsResourceHandle rtv, GraphicsResourceHandle dsv);
    void clear_render_target(GraphicsResourceHandle rtv, float4 color);
    void clear_depth_stencil(GraphicsResourceHandle dsv, uint32_t clear_flags, f32 depth, uint8_t stencil);

    void set_shader_resources(ShaderStage stage, uint32_t start_slot, Span<GraphicsResourceHandle> srvs);
    void set_samplers(ShaderStage stage, uint32_t start_slot, Span<GraphicsResourceHandle> samplers);
    void set_constant_buffers(ShaderStage stage, uint32_t start_slot, Span<GraphicsResourceHandle> buffers);

    void* map(GraphicsResourceHandle buffer);
    void unmap(GraphicsResourceHandle buffer);

    void begin_frame();
    void end_frame();

    // Forget the cached shaders / input layout / rasterizer state. Call after code that binds
    // state on the raw ID3D11DeviceContext (DirectXTK effects, ImGui), or the next set_* call
    // may be skipped while the device actually has something else bound.
    void invalidate_state_cache();

    void flush();

    // Compute Shader interface
    inline void execute_compute_item(ComputeItem const& item);
    void execute_compute_items(Span<ComputeItem> const& items);

    void begin_debug_event(std::string_view name);
    void end_debug_event();
    void set_debug_marker(std::string_view name);

    // Render interface owner
    class Dx11RenderInterface* m_owner = nullptr;

    // D3D11 implementation details
    ID3D11DeviceContext* m_context = nullptr;

    // State tracking
    struct
    {
        ID3D11PixelShader* ps = nullptr;
        ID3D11VertexShader* vs = nullptr;
        GraphicsResourceHandle input_layout;
        GraphicsResourceHandle rs;
    } m_prev_render_state;
};

class Dx11RenderInterface final : public IRenderInterface
{
    CLASS_BASE(Dx11RenderInterface);

    // #TODO: Remove all friend classes
    friend class Graphics::Renderer;
    friend class Material;
    friend class MaterialInstance;
    friend class GraphicsThread;
    friend struct Dx11RenderContext;
    friend class GameEngine;

public:
    Dx11RenderInterface() = default;
    ~Dx11RenderInterface() override = default;

    void init();
    void shutdown();

    GraphicsResourceHandle create_buffer(BufferDesc const& desc, SubresourceData const* initial_data = nullptr, std::string_view debug_name = "");
    GraphicsResourceHandle create_shader_resource_view(GraphicsResourceHandle src_buffer, SrvDesc const& desc, std::string_view debug_name = "");
    GraphicsResourceHandle create_shader_resource_view(GraphicsResourceHandle src_buffer, std::string_view debug_name = "");
    GraphicsResourceHandle create_unordered_access_view(GraphicsResourceHandle src_buffer, UavDesc const& desc, std::string_view debug_name = "");
    GraphicsResourceHandle create_unordered_access_view(GraphicsResourceHandle src_buffer, std::string_view debug_name = "");
    GraphicsResourceHandle create_depth_stencil_view(GraphicsResourceHandle src_buffer, DsvDesc const& desc, std::string_view debug_name = "");
    GraphicsResourceHandle create_input_layout(InputLayoutDesc input_layout_elements, void* shader_code, uint32_t shader_code_length);
    GraphicsResourceHandle create_sampler_state(SamplerStateDesc sampler_state_desc, std::string_view name = "");
    GraphicsResourceHandle create_rasterizer_state(RasterizerStateDesc desc, std::string_view name = "");
    GraphicsResourceHandle create_blend_state(BlendStateDesc desc, std::string_view name = "");
    GraphicsResourceHandle create_depth_stencil_state(DepthStencilDesc desc, std::string_view name = "");

    GraphicsResourceHandle create_texture(Texture1DDesc const& desc, void* initial_data, std::string_view name = "");
    GraphicsResourceHandle create_texture(Texture2DDesc const& desc, void* initial_data, std::string_view name = "");
    GraphicsResourceHandle create_texture(Texture3DDesc const& desc, void* initial_data, std::string_view name = "");

    GraphicsResourceHandle create_render_target_view(GraphicsResourceHandle resource, RtvDesc const& desc, std::string_view name = "");
    GraphicsResourceHandle create_render_target_view(GraphicsResourceHandle resource, std::string_view name = "");

    SwapchainHandle create_swapchain(SwapChainDesc const& desc, std::string_view debug_name = "");
    void release_swapchain(SwapchainHandle h);
    void present(SwapchainHandle swapchain_handle, uint32_t sync_interval = 0, uint32_t flags = 0);
    void resize_swapchain(SwapchainHandle swapchain_handle, uint32_t w, uint32_t h);

    // Waitable swapchains only (created with DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT). Both return failure
    // (false / nullptr) when IDXGISwapChain2 is unavailable, so callers can fall back to not waiting.
    // set_maximum_frame_latency: how many frames the CPU may queue ahead of the GPU (1..16).
    // get_frame_latency_waitable_object: returns a NEW handle on every call; the caller owns it and must CloseHandle it.
    bool set_maximum_frame_latency(SwapchainHandle swapchain_handle, uint32_t max_latency);
    HANDLE get_frame_latency_waitable_object(SwapchainHandle swapchain_handle);

    GraphicsResourceHandle get_swapchain_buffer(SwapchainHandle swapchain, uint32_t buffer);

    inline Texture2DDesc get_texture_2d_desc(GraphicsResourceHandle const& resource) const;

    void release_resource(GraphicsResourceHandle& h);

    Dx11RenderContext& begin_context()
    {
        m_active_render_context.m_owner = this;
        m_active_render_context.m_context = m_context.Get();
        return m_active_render_context;
    }

    void flush_context(Dx11RenderContext& ctx)
    {
        ctx.flush();
    }

    void flush()
    {
        m_context->ClearState();
        m_context->Flush();
    }

    template <typename T>
    T* get_raw_resource_as(GraphicsResourceHandle h)
    {
        if (!h.is_valid())
        {
            return nullptr;
        }

        SlotHandle slot_handle = { h.data.id, h.data.gen };
        switch (h.data.type)
        {
            case GraphicsResourceType::Texture:
            case GraphicsResourceType::Buffer:
                return reinterpret_cast<T*>(m_resources.get(slot_handle).Get());
            case GraphicsResourceType::ShaderResourceView:
                return reinterpret_cast<T*>(m_srvs.get(slot_handle).Get());
            case GraphicsResourceType::DepthStencilView:
                return reinterpret_cast<T*>(m_dsvs.get(slot_handle).Get());
            case GraphicsResourceType::UnorderedAccessView:
                return reinterpret_cast<T*>(m_uavs.get(slot_handle).Get());
            case GraphicsResourceType::InputLayout:
                return reinterpret_cast<T*>(m_input_layouts.get(slot_handle).Get());
            case GraphicsResourceType::SamplerState:
                return reinterpret_cast<T*>(m_sampler_states.get(slot_handle).Get());
            case GraphicsResourceType::RasterizerState:
                return reinterpret_cast<T*>(m_rasterizer_states.get(slot_handle).Get());
            case GraphicsResourceType::BlendState:
                return reinterpret_cast<T*>(m_blend_states.get(slot_handle).Get());
            case GraphicsResourceType::DepthStencilState:
                return reinterpret_cast<T*>(m_depth_stencil_states.get(slot_handle).Get());
            case GraphicsResourceType::RenderTargetView:
                return reinterpret_cast<T*>(m_rtvs.get(slot_handle).Get());
            default:
                ASSERT("Unsupported type.");
                break;
        }
        return nullptr;
    }

    ID3D11Device* get_dx11_device() const
    {
        return m_device.Get();
    }

    ID3D11DeviceContext* get_dx11_device_context() const
    {
        return m_context.Get();
    }

    bool init_imgui()
    {
        extern bool ImGui_ImplDX11_Init(ID3D11Device * device, ID3D11DeviceContext * device_context);
        return ImGui_ImplDX11_Init(m_device.Get(), m_context.Get());
    }

private:
    ID3D11Resource* get_raw_resource(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        switch (h.data.type)
        {
            case GraphicsResourceType::Texture:
            case GraphicsResourceType::Buffer:
                return m_resources.get({ h.data.id, h.data.gen }).Get();
            case GraphicsResourceType::ShaderResourceView:
            case GraphicsResourceType::DepthStencilView:
            case GraphicsResourceType::UnorderedAccessView:
            case GraphicsResourceType::InputLayout:
            default:
                ASSERT("Unsupported type.");
                break;
        }
        return nullptr;
    }

    ID3D11Buffer* get_raw_buffer(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        ASSERT(h.data.type == GraphicsResourceType::Buffer);
        return static_cast<ID3D11Buffer*>(m_resources.get({ h.data.id, h.data.gen }).Get());
    }

    ID3D11ShaderResourceView* get_raw_srv(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        ASSERT(h.data.type == GraphicsResourceType::ShaderResourceView);
        return m_srvs.get({ h.data.id, h.data.gen }).Get();
    }

    ID3D11SamplerState* get_raw_sampler(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        ASSERT(h.data.type == GraphicsResourceType::SamplerState);
        return m_sampler_states.get({ h.data.id, h.data.gen }).Get();
    }

    ID3D11UnorderedAccessView* get_raw_uav(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        ASSERT(h.data.type == GraphicsResourceType::UnorderedAccessView);
        return m_uavs.get({ h.data.id, h.data.gen }).Get();
    }

    ID3D11RenderTargetView* get_raw_rtv(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        ASSERT(h.data.type == GraphicsResourceType::RenderTargetView);
        return m_rtvs.get({ h.data.id, h.data.gen }).Get();
    }

    ID3D11InputLayout* get_raw_input_layout(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        SlotHandle handle = { h.data.id, h.data.gen };
        if (!m_input_layouts.has(handle))
        {
            return nullptr;
        }

        ASSERT(h.data.type == GraphicsResourceType::InputLayout);
        return m_input_layouts.get({ h.data.id, h.data.gen }).Get();
    }

    ID3D11Texture2D* get_raw_texture_2d(GraphicsResourceHandle h) const
    {
        if (!h)
        {
            return nullptr;
        }

        ASSERT(h.data.type == GraphicsResourceType::Texture);
        return static_cast<ID3D11Texture2D*>(m_resources.get({ h.data.id, h.data.gen }).Get());
    }

private:
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDXGIFactory> m_factory;

    ComPtr<IWICImagingFactory> m_wic_factory;
    ComPtr<ID3DUserDefinedAnnotation> m_user_defined_annotations;

    SlotVector<ComPtr<ID3D11Resource>> m_resources;
    SlotVector<ComPtr<ID3D11ShaderResourceView>> m_srvs;
    SlotVector<ComPtr<ID3D11UnorderedAccessView>> m_uavs;
    SlotVector<ComPtr<ID3D11DepthStencilView>> m_dsvs;
    SlotVector<ComPtr<ID3D11RenderTargetView>> m_rtvs;
    SlotVector<ComPtr<ID3D11InputLayout>> m_input_layouts;
    SlotVector<ComPtr<ID3D11SamplerState>> m_sampler_states;
    SlotVector<ComPtr<ID3D11RasterizerState>> m_rasterizer_states;
    SlotVector<ComPtr<ID3D11BlendState>> m_blend_states;
    SlotVector<ComPtr<ID3D11DepthStencilState>> m_depth_stencil_states;
    SlotVector<ComPtr<IDXGISwapChain>> m_swapchains;

    Dx11RenderContext m_active_render_context;
};

#include "Dx11RenderInterface.inl"
