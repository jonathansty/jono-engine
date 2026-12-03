#include "graphics.pch.h"
#include "RenderInterface.h"

#include "cli/CommandLine.h"
#include "core/GlobalContext.h"
#include "core/Memory.h"
#include <dxgi1_4.h>

REGISTER_TYPE("/Types/Dx11RenderInterface", Dx11RenderInterface);
SERIALIZE_FN(Dx11RenderInterface) {}

RenderInterface* get_ri()
{
    return reinterpret_cast<RenderInterface*>(get_global_context()->m_render_interface);
}

namespace Helpers
{

inline void set_debug_object_name(ID3D11DeviceChild* obj, std::string_view name)
{
    ENSURE_HR(obj->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.data()));
}

inline void set_debug_object_name(IDXGIObject* obj, std::string_view name)
{
    ENSURE_HR(obj->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.data()));
}

} // namespace Helpers

void Dx11RenderInterface::init()
{
    MEMORY_TAG(MemoryCategory::Graphics);

    // Reserve some initial sizes
    m_resources.grow(1024);
    m_srvs.grow(2048);
    m_uavs.grow(512);
    m_dsvs.grow(512);
    m_rtvs.grow(512);
    m_input_layouts.grow(128);
    m_sampler_states.grow(64);
    m_rasterizer_states.grow(64);
    m_blend_states.grow(64);
    m_depth_stencil_states.grow(64);
    m_swapchains.grow(1);

    // Create Direct3D 11 factory
    {
        ENSURE_HR(CreateDXGIFactory(IID_PPV_ARGS(&m_factory)));
        Helpers::set_debug_object_name(m_factory.Get(), "DXGI Factory");

        // Define the ordering of feature levels that Direct3D attempts to create.
        D3D_FEATURE_LEVEL feature_levels[] = {
            D3D_FEATURE_LEVEL_11_1,
        };
        D3D_FEATURE_LEVEL feature_level;

        uint32_t creation_flag = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

        // #todo
        bool debug_layer = Cli::has_arg("-d3d-debug");
        if (debug_layer)
        {
            creation_flag |= D3D11_CREATE_DEVICE_DEBUG;
            debug_layer = true;
        }

        ENSURE_HR(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, creation_flag, feature_levels, static_cast<UINT>(std::size(feature_levels)), D3D11_SDK_VERSION, &m_device, &feature_level, &m_context));

        if (debug_layer)
        {
            bool do_breaks = Cli::has_arg("-d3d-break");
            ComPtr<ID3D11InfoQueue> info_queue;
            m_device->QueryInterface(IID_PPV_ARGS(&info_queue));
            if (info_queue)
            {
                if (do_breaks)
                {
                    info_queue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, TRUE);
                    info_queue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_WARNING, TRUE);
                }

#if 1 // Filter the warnings out
                D3D11_INFO_QUEUE_FILTER filter{};
                filter.DenyList.NumSeverities = 1;
                D3D11_MESSAGE_SEVERITY severities[1] = {
                    D3D11_MESSAGE_SEVERITY_WARNING
                };
                filter.DenyList.pSeverityList = severities;
                info_queue->AddStorageFilterEntries(&filter);
#endif
            }
        }
    }

    if (!m_wic_factory)
    {
        HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_wic_factory));
        if (FAILED(hr))
        {
            FAILMSG("Create WIC Factory Failed");
        }
    }

    ENSURE_HR(m_context->QueryInterface(IID_PPV_ARGS(&m_user_defined_annotations)));
}

void Dx11RenderInterface::shutdown()
{
    // #TODO: Implement warning for leaks
    m_resources.clear();
    m_swapchains.clear();
}

GraphicsResourceHandle Dx11RenderInterface::create_buffer(BufferDesc const& desc, SubresourceData const* initial_data, std::string_view debug_name)
{
    ComPtr<ID3D11Buffer> buffer;
    if (initial_data && initial_data->pSysMem)
    {
        D3D11_SUBRESOURCE_DATA subresource_data = *initial_data;
        ENSURE_HR(m_device->CreateBuffer(&desc, &subresource_data, buffer.GetAddressOf()));
    }
    else
    {
        ENSURE_HR(m_device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf()));
    }

    Helpers::set_debug_object_name(buffer.Get(), debug_name);

    SlotHandle slot_handle = m_resources.push(buffer);
    return GraphicsResourceHandle(GraphicsResourceType::Buffer, slot_handle.gen, slot_handle.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_shader_resource_view(GraphicsResourceHandle src_buffer, SrvDesc const& desc, std::string_view debug_name)
{
    ComPtr<ID3D11ShaderResourceView> srv;

    ID3D11Resource* resource = get_raw_resource(src_buffer);
    ENSURE_HR(m_device->CreateShaderResourceView(resource, &desc, srv.GetAddressOf()));

    Helpers::set_debug_object_name(srv.Get(), debug_name);

    SlotHandle h = m_srvs.push(srv);
    return GraphicsResourceHandle(GraphicsResourceType::ShaderResourceView, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_shader_resource_view(GraphicsResourceHandle src_buffer, std::string_view debug_name)
{
    ComPtr<ID3D11ShaderResourceView> srv;

    ID3D11Resource* resource = get_raw_resource(src_buffer);
    ENSURE_HR(m_device->CreateShaderResourceView(resource, nullptr, srv.GetAddressOf()));

    Helpers::set_debug_object_name(srv.Get(), debug_name);

    SlotHandle h = m_srvs.push(srv);
    return GraphicsResourceHandle(GraphicsResourceType::ShaderResourceView, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_unordered_access_view(GraphicsResourceHandle src_buffer, UavDesc const& desc, std::string_view debug_name)
{
    ComPtr<ID3D11UnorderedAccessView> uav;
    ID3D11Resource* resource = get_raw_resource(src_buffer);
    ENSURE_HR(m_device->CreateUnorderedAccessView(resource, &desc, &uav));

    Helpers::set_debug_object_name(uav.Get(), debug_name);

    SlotHandle h = m_uavs.push(uav);
    return GraphicsResourceHandle(GraphicsResourceType::UnorderedAccessView, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_unordered_access_view(GraphicsResourceHandle src_buffer, std::string_view debug_name)
{
    ComPtr<ID3D11UnorderedAccessView> uav;
    ID3D11Resource* resource = get_raw_resource(src_buffer);
    ENSURE_HR(m_device->CreateUnorderedAccessView(resource, nullptr, &uav));

    Helpers::set_debug_object_name(uav.Get(), debug_name);

    SlotHandle h = m_uavs.push(uav);
    return GraphicsResourceHandle(GraphicsResourceType::UnorderedAccessView, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_depth_stencil_view(GraphicsResourceHandle src_buffer, DsvDesc const& desc, std::string_view debug_name)
{
    ComPtr<ID3D11DepthStencilView> dsv;
    ENSURE_HR(m_device->CreateDepthStencilView(get_raw_resource(src_buffer), &desc, dsv.ReleaseAndGetAddressOf()));

    Helpers::set_debug_object_name(dsv.Get(), debug_name);

    SlotHandle h = m_dsvs.push(dsv);
    return GraphicsResourceHandle(GraphicsResourceType::DepthStencilView, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_input_layout(InputLayoutDesc input_layout_elements, void* shader_code, uint32_t shader_code_length)
{
    ComPtr<ID3D11InputLayout> input_layout;
    ENSURE_HR(m_device->CreateInputLayout(input_layout_elements.data(), static_cast<UINT>(input_layout_elements.size()), shader_code, static_cast<UINT>(shader_code_length), &input_layout));

    SlotHandle h = m_input_layouts.push(input_layout);
    return GraphicsResourceHandle(GraphicsResourceType::InputLayout, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_sampler_state(SamplerStateDesc sampler_state_desc, std::string_view name)
{
    ComPtr<ID3D11SamplerState> ss;
    ENSURE_HR(m_device->CreateSamplerState(&sampler_state_desc, ss.ReleaseAndGetAddressOf()));
    Helpers::set_debug_object_name(ss.Get(), name);

    SlotHandle h = m_sampler_states.push(ss);
    return GraphicsResourceHandle(GraphicsResourceType::SamplerState, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_rasterizer_state(RasterizerStateDesc desc, std::string_view name)
{
    ComPtr<ID3D11RasterizerState> rs;
    ENSURE_HR(m_device->CreateRasterizerState(&desc, rs.ReleaseAndGetAddressOf()));
    Helpers::set_debug_object_name(rs.Get(), name);

    SlotHandle h = m_rasterizer_states.push(rs);
    return GraphicsResourceHandle(GraphicsResourceType::RasterizerState, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_blend_state(BlendStateDesc desc, std::string_view name)
{
    ComPtr<ID3D11BlendState> bs;
    ENSURE_HR(m_device->CreateBlendState(&desc, bs.ReleaseAndGetAddressOf()));
    Helpers::set_debug_object_name(bs.Get(), name);

    SlotHandle h = m_blend_states.push(bs);
    return GraphicsResourceHandle(GraphicsResourceType::BlendState, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_depth_stencil_state(DepthStencilDesc desc, std::string_view name)
{
    ComPtr<ID3D11DepthStencilState> dss;
    ENSURE_HR(m_device->CreateDepthStencilState(&desc, dss.ReleaseAndGetAddressOf()));
    Helpers::set_debug_object_name(dss.Get(), name);

    SlotHandle h = m_depth_stencil_states.push(dss);
    return GraphicsResourceHandle(GraphicsResourceType::DepthStencilState, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_texture(Texture1DDesc const& desc, void* initial_data, std::string_view name)
{
    ComPtr<ID3D11Texture1D> res;
    if (initial_data != nullptr)
    {
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = initial_data;
        ENSURE_HR(m_device->CreateTexture1D(&desc, &data, &res));
    }
    else
    {
        ENSURE_HR(m_device->CreateTexture1D(&desc, nullptr, &res));
    }

    ComPtr<ID3D11Resource> gen_res;
    res.As<ID3D11Resource>(&gen_res);
    Helpers::set_debug_object_name(gen_res.Get(), name);

    SlotHandle handle = m_resources.push(gen_res);
    return GraphicsResourceHandle(GraphicsResourceType::Texture, handle.gen, handle.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_texture(Texture2DDesc const& desc, void* initial_data, std::string_view name)
{
    ComPtr<ID3D11Texture2D> res;
    if (initial_data != nullptr)
    {
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = initial_data;
        data.SysMemPitch = sizeof(u32) * desc.Width;
        ENSURE_HR(m_device->CreateTexture2D(&desc, &data, &res));
    }
    else
    {
        ENSURE_HR(m_device->CreateTexture2D(&desc, nullptr, &res));
    }

    ComPtr<ID3D11Resource> gen_res;
    res.As<ID3D11Resource>(&gen_res);
    Helpers::set_debug_object_name(gen_res.Get(), name);

    SlotHandle handle = m_resources.push(gen_res);
    return GraphicsResourceHandle(GraphicsResourceType::Texture, handle.gen, handle.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_texture(Texture3DDesc const& desc, void* initial_data, std::string_view name)
{
    ComPtr<ID3D11Texture3D> res;
    if (initial_data != nullptr)
    {
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = initial_data;
        ENSURE_HR(m_device->CreateTexture3D(&desc, &data, &res));
    }
    else
    {
        ENSURE_HR(m_device->CreateTexture3D(&desc, nullptr, &res));
    }

    ComPtr<ID3D11Resource> gen_res;
    res.As<ID3D11Resource>(&gen_res);
    Helpers::set_debug_object_name(gen_res.Get(), name);

    SlotHandle handle = m_resources.push(gen_res);
    return GraphicsResourceHandle(GraphicsResourceType::Texture, handle.gen, handle.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_render_target_view(GraphicsResourceHandle resource, RtvDesc const& desc, std::string_view debug_name)
{
    ID3D11Resource* res = get_raw_resource(resource);

    ComPtr<ID3D11RenderTargetView> rtv;
    ENSURE_HR(m_device->CreateRenderTargetView(res, &desc, &rtv));
    Helpers::set_debug_object_name(rtv.Get(), debug_name);

    SlotHandle h = m_rtvs.push(rtv);
    return GraphicsResourceHandle(GraphicsResourceType::RenderTargetView, h.gen, h.id);
}

GraphicsResourceHandle Dx11RenderInterface::create_render_target_view(GraphicsResourceHandle resource, std::string_view debug_name)
{
    ID3D11Resource* res = get_raw_resource(resource);

    ComPtr<ID3D11RenderTargetView> rtv;
    ENSURE_HR(m_device->CreateRenderTargetView(res, nullptr, &rtv));
    Helpers::set_debug_object_name(rtv.Get(), debug_name);

    SlotHandle h = m_rtvs.push(rtv);
    return GraphicsResourceHandle(GraphicsResourceType::RenderTargetView, h.gen, h.id);
}

SwapchainHandle Dx11RenderInterface::create_swapchain(SwapChainDesc const& desc, std::string_view debug_name)
{
    ComPtr<IDXGISwapChain> swapchain;
    ENSURE_HR(m_factory->CreateSwapChain(m_device.Get(), const_cast<SwapChainDesc*>(&desc), &swapchain));
    Helpers::set_debug_object_name(swapchain.Get(), debug_name);

    SlotHandle h = m_swapchains.push(swapchain);
    return SwapchainHandle(h.gen, h.id);
}

void Dx11RenderInterface::release_swapchain(SwapchainHandle h)
{
    SlotHandle slot_handle(h.data.id, h.data.gen);
    m_swapchains.erase(slot_handle);
}

void Dx11RenderInterface::present(SwapchainHandle swapchain_handle, uint32_t sync_interval, uint32_t flags)
{
    SlotHandle slot_handle(swapchain_handle.data.id, swapchain_handle.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_swapchains.get(slot_handle);

    swapchain->Present(sync_interval, flags);
}

void Dx11RenderInterface::resize_swapchain(SwapchainHandle swapchain_handle, uint32_t w, uint32_t h)
{
    SlotHandle slot_handle(swapchain_handle.data.id, swapchain_handle.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_swapchains.get(slot_handle);

    DXGI_SWAP_CHAIN_DESC desc{};
    swapchain->GetDesc(&desc);
    swapchain->ResizeBuffers(desc.BufferCount, w, h, desc.BufferDesc.Format, desc.Flags);
}

bool Dx11RenderInterface::set_maximum_frame_latency(SwapchainHandle swapchain_handle, uint32_t max_latency)
{
    SlotHandle slot_handle(swapchain_handle.data.id, swapchain_handle.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_swapchains.get(slot_handle);
    ASSERT(swapchain);

    ComPtr<IDXGISwapChain2> sc2;
    if (FAILED(swapchain.As(&sc2)))
    {
        return false;
    }
    return SUCCEEDED(sc2->SetMaximumFrameLatency(max_latency));
}

HANDLE Dx11RenderInterface::get_frame_latency_waitable_object(SwapchainHandle swapchain_handle)
{
    SlotHandle slot_handle(swapchain_handle.data.id, swapchain_handle.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_swapchains.get(slot_handle);
    ASSERT(swapchain);

    ComPtr<IDXGISwapChain2> sc2;
    if (FAILED(swapchain.As(&sc2)))
    {
        return nullptr;
    }
    return sc2->GetFrameLatencyWaitableObject();
}

GraphicsResourceHandle Dx11RenderInterface::get_swapchain_buffer(SwapchainHandle h, uint32_t buffer)
{
    SlotHandle slot_handle(h.data.id, h.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_swapchains.get(slot_handle);
    ASSERT(swapchain);

    ComPtr<IDXGISwapChain3> sc;
    ENSURE_HR(swapchain->QueryInterface<IDXGISwapChain3>(&sc));

    ComPtr<ID3D11Texture2D> tex;
    HRESULT hr = sc->GetBuffer(buffer, IID_PPV_ARGS(&tex));
    ENSURE_HR(hr);

    SlotHandle buffer_handle = m_resources.push(tex);
    return GraphicsResourceHandle(GraphicsResourceType::Texture, buffer_handle.gen, buffer_handle.id);
}

void Dx11RenderInterface::release_resource(GraphicsResourceHandle& h)
{
    if (!h.is_valid())
    {
        return;
    }

    SlotHandle slot_handle{ h.data.id, h.data.gen };
    switch (h.data.type)
    {
        case GraphicsResourceType::ShaderResourceView:
            m_srvs.erase(slot_handle);
            break;
        case GraphicsResourceType::UnorderedAccessView:
            m_uavs.erase(slot_handle);
            break;
        case GraphicsResourceType::InputLayout:
            m_input_layouts.erase(slot_handle);
            break;
        case GraphicsResourceType::RenderTargetView:
            m_rtvs.erase(slot_handle);
            break;
        case GraphicsResourceType::RasterizerState:
            m_rasterizer_states.erase(slot_handle);
            break;
        case GraphicsResourceType::Texture:
        case GraphicsResourceType::Buffer:
            m_resources.erase(slot_handle);
            break;
        default:
            ASSERT("Unsupported type!");
            break;
    }
    h = GraphicsResourceHandle::invalid();
}

void* Dx11RenderContext::map(GraphicsResourceHandle buffer)
{
    D3D11_MAPPED_SUBRESOURCE resource{};

    ID3D11Buffer* b = m_owner->get_raw_buffer(buffer);
    ENSURE_HR(m_context->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &resource));
    return resource.pData;
}

void Dx11RenderContext::unmap(GraphicsResourceHandle buffer)
{
    ID3D11Buffer* b = m_owner->get_raw_buffer(buffer);
    m_context->Unmap(b, 0);
}

void Dx11RenderContext::clear_targets(GraphicsResourceHandle rtv, GraphicsResourceHandle dsv, float4 color, uint32_t clear_flags, f32 depth, uint8_t stencil)
{
    f32 col[4] = { color.x, color.y, color.z, color.w };
    m_context->ClearRenderTargetView(m_owner->get_raw_resource_as<ID3D11RenderTargetView>(rtv), col);
    m_context->ClearDepthStencilView(m_owner->get_raw_resource_as<ID3D11DepthStencilView>(dsv), clear_flags, depth, stencil);
}

void Dx11RenderContext::set_target(GraphicsResourceHandle rtv, GraphicsResourceHandle dsv)
{
    ID3D11RenderTargetView* dx11_rtv = nullptr;
    UINT num_views = 0;
    if (rtv)
    {
        dx11_rtv = m_owner->get_raw_resource_as<ID3D11RenderTargetView>(rtv);
        num_views = 1;
    }

    ID3D11DepthStencilView* dx11_dsv = nullptr;
    if (dsv)
    {
        dx11_dsv = m_owner->get_raw_resource_as<ID3D11DepthStencilView>(dsv);
    }

    if (num_views != 0)
    {
        m_context->OMSetRenderTargets(num_views, &dx11_rtv, dx11_dsv);
    }
    else
    {
        m_context->OMSetRenderTargets(0, nullptr, dx11_dsv);
    }
}

void Dx11RenderContext::clear_render_target(GraphicsResourceHandle rtv, float4 color)
{
    FLOAT col[4] = { color.r, color.g, color.b, color.a };
    m_context->ClearRenderTargetView(m_owner->get_raw_resource_as<ID3D11RenderTargetView>(rtv), col);
}

void Dx11RenderContext::clear_depth_stencil(GraphicsResourceHandle dsv, uint32_t clear_flags, f32 depth, uint8_t stencil)
{
    ID3D11DepthStencilView* dx11_view = m_owner->get_raw_resource_as<ID3D11DepthStencilView>(dsv);
    ASSERT(dx11_view);
    m_context->ClearDepthStencilView(dx11_view, clear_flags, depth, stencil);
}

void Dx11RenderContext::set_shader_resources(ShaderStage stage, uint32_t start_slot, Span<GraphicsResourceHandle> srvs)
{
    ASSERT(srvs.size() < 128);
    ID3D11ShaderResourceView* views[128];
    UINT num_views = std::min(static_cast<UINT>(srvs.size()), static_cast<UINT>(128));
    for (size_t j = 0; j < num_views; ++j)
    {
        views[j] = m_owner->get_raw_srv(srvs[j]);
    }

    if ((stage & ShaderStage::Vertex) == ShaderStage::Vertex)
        m_context->VSSetShaderResources(start_slot, num_views, views);
    if ((stage & ShaderStage::Pixel) == ShaderStage::Pixel)
        m_context->PSSetShaderResources(start_slot, num_views, views);
    if ((stage & ShaderStage::Compute) == ShaderStage::Compute)
        m_context->CSSetShaderResources(start_slot, num_views, views);
    if ((stage & ShaderStage::Domain) == ShaderStage::Domain)
        m_context->DSSetShaderResources(start_slot, num_views, views);
    if ((stage & ShaderStage::Geometry) == ShaderStage::Geometry)
        m_context->GSSetShaderResources(start_slot, num_views, views);
    if ((stage & ShaderStage::Hull) == ShaderStage::Hull)
        m_context->HSSetShaderResources(start_slot, num_views, views);
}

void Dx11RenderContext::set_samplers(ShaderStage stage, uint32_t start_slot, Span<GraphicsResourceHandle> samplers)
{
    ASSERT(samplers.size() < 16);
    ID3D11SamplerState* raw_samplers[16];
    UINT num_views = std::min(static_cast<UINT>(samplers.size()), static_cast<UINT>(16));
    for (size_t j = 0; j < num_views; ++j)
    {
        raw_samplers[j] = m_owner->get_raw_sampler(samplers[j]);
    }

    if ((stage & ShaderStage::Vertex) == ShaderStage::Vertex)
        m_context->VSSetSamplers(start_slot, num_views, raw_samplers);
    if ((stage & ShaderStage::Pixel) == ShaderStage::Pixel)
        m_context->PSSetSamplers(start_slot, num_views, raw_samplers);
    if ((stage & ShaderStage::Compute) == ShaderStage::Compute)
        m_context->CSSetSamplers(start_slot, num_views, raw_samplers);
    if ((stage & ShaderStage::Domain) == ShaderStage::Domain)
        m_context->DSSetSamplers(start_slot, num_views, raw_samplers);
    if ((stage & ShaderStage::Geometry) == ShaderStage::Geometry)
        m_context->GSSetSamplers(start_slot, num_views, raw_samplers);
    if ((stage & ShaderStage::Hull) == ShaderStage::Hull)
        m_context->HSSetSamplers(start_slot, num_views, raw_samplers);
}

void Dx11RenderContext::set_constant_buffers(ShaderStage stage, uint32_t start_slot, Span<GraphicsResourceHandle> buffers)
{
    // #TODO: Find max number of buffers
    ASSERT(buffers.size() < 16);
    ID3D11Buffer* raw_buffers[16];
    UINT num_views = std::min(static_cast<UINT>(buffers.size()), static_cast<UINT>(16));
    for (size_t j = 0; j < num_views; ++j)
    {
        raw_buffers[j] = m_owner->get_raw_buffer(buffers[j]);
    }

    if ((stage & ShaderStage::Vertex) == ShaderStage::Vertex)
        m_context->VSSetConstantBuffers(start_slot, num_views, raw_buffers);
    if ((stage & ShaderStage::Pixel) == ShaderStage::Pixel)
        m_context->PSSetConstantBuffers(start_slot, num_views, raw_buffers);
    if ((stage & ShaderStage::Compute) == ShaderStage::Compute)
        m_context->CSSetConstantBuffers(start_slot, num_views, raw_buffers);
    if ((stage & ShaderStage::Domain) == ShaderStage::Domain)
        m_context->DSSetConstantBuffers(start_slot, num_views, raw_buffers);
    if ((stage & ShaderStage::Geometry) == ShaderStage::Geometry)
        m_context->GSSetConstantBuffers(start_slot, num_views, raw_buffers);
    if ((stage & ShaderStage::Hull) == ShaderStage::Hull)
        m_context->HSSetConstantBuffers(start_slot, num_views, raw_buffers);
}

void Dx11RenderContext::begin_frame()
{
    m_context->ClearState();
    invalidate_state_cache();
}

void Dx11RenderContext::invalidate_state_cache()
{
    m_prev_render_state.vs = nullptr;
    m_prev_render_state.ps = nullptr;
    m_prev_render_state.input_layout = GraphicsResourceHandle::invalid();
    m_prev_render_state.rs = GraphicsResourceHandle::invalid();
}

void Dx11RenderContext::end_frame()
{
}

void Dx11RenderContext::flush()
{
    m_context->Flush();
}

void Dx11RenderContext::execute_compute_items(Span<ComputeItem> const& items)
{
    for (ComputeItem const& item : items)
    {
        std::array<ID3D11ShaderResourceView*, 128> srvs = {};
        std::array<ID3D11UnorderedAccessView*, 128> uavs = {};
        std::array<ID3D11Buffer*, 128> cbs = {};

        for (size_t i = 0; i < item.srvs.size(); ++i)
        {
            srvs[i] = m_owner->get_raw_srv(item.srvs[i]);
        }

        for (size_t i = 0; i < item.uavs.size(); ++i)
        {
            uavs[i] = m_owner->get_raw_uav(item.uavs[i]);
        }

        for (size_t i = 0; i < item.cbs.size(); ++i)
        {
            cbs[i] = m_owner->get_raw_buffer(item.cbs[i]);
        }

        m_context->CSSetUnorderedAccessViews(0, static_cast<UINT>(item.uavs.size()), uavs.data(), nullptr);
        m_context->CSSetConstantBuffers(0, static_cast<UINT>(item.cbs.size()), cbs.data());
        m_context->CSSetShaderResources(0, static_cast<UINT>(item.srvs.size()), srvs.data());
        m_context->CSSetShader(item.shader, nullptr, 0);
        m_context->Dispatch(item.dispatch_x, item.dispatch_y, item.dispatch_z);
    }

    m_context->CSSetUnorderedAccessViews(0, 0, nullptr, nullptr);
    m_context->CSSetShaderResources(0, 0, nullptr);
    m_context->CSSetConstantBuffers(0, 0, nullptr);
}

thread_local static std::wstring s_tmp_string = std::wstring();

void Dx11RenderContext::begin_debug_event(std::string_view name)
{
    s_tmp_string = std::wstring(name.begin(), name.end());
    m_owner->m_user_defined_annotations->BeginEvent(s_tmp_string.c_str());
}

void Dx11RenderContext::end_debug_event()
{
    m_owner->m_user_defined_annotations->EndEvent();
}

void Dx11RenderContext::set_debug_marker(std::string_view name)
{
    s_tmp_string = std::wstring(name.begin(), name.end());
    m_owner->m_user_defined_annotations->SetMarker(s_tmp_string.c_str());
}
