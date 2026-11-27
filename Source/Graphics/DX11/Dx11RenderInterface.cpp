#include "Graphics.pch.h"
#include "Core/GlobalContext.h"
#include "RenderInterface.h"

REGISTER_TYPE("/Types/Dx11RenderInterface", Dx11RenderInterface);
SERIALIZE_FN(Dx11RenderInterface) {}

RenderInterface* GetRI()
{
    return reinterpret_cast<RenderInterface*>(get_global_context()->m_render_interface);
}

namespace Helpers
{
inline void SetDebugObjectName(ID3D11DeviceChild* obj, std::string_view const& name)
{
    ENSURE_HR(obj->SetPrivateData(WKPDID_D3DDebugObjectName, UINT(name.size()), name.data()));
}
inline void SetDebugObjectName(IDXGIObject* obj, std::string_view const& name)
{
    ENSURE_HR(obj->SetPrivateData(WKPDID_D3DDebugObjectName, UINT(name.size()), name.data()));
}
} // namespace Helpers

void Dx11RenderInterface::Init()
{
    MEMORY_TAG(MemoryCategory::Graphics);

    // Reserve some initial sizes
    m_Resources.grow(1024);
    m_SRVs.grow(2048);
    m_UAVs.grow(512);
    m_DSVs.grow(512);
    m_RTVs.grow(512);
    m_InputLayouts.grow(128);
    m_SamplerStates.grow(64);
    m_RasterizerStates.grow(64);
    m_BlendStates.grow(64);
    m_DepthStencilStates.grow(64);
    m_SwapChains.grow(1);

    // Create Direct3D 11 factory
    {
        ENSURE_HR(CreateDXGIFactory(IID_PPV_ARGS(&m_Factory)));
        Helpers::SetDebugObjectName(m_Factory.Get(), "DXGI Factory");

        // Define the ordering of feature levels that Direct3D attempts to create.
        D3D_FEATURE_LEVEL featureLevels[] = {
            D3D_FEATURE_LEVEL_11_1,
        };
        D3D_FEATURE_LEVEL featureLevel;

        uint32_t creation_flag = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

        // #todo
        bool debug_layer = Cli::has_arg("-d3d-debug");
        if (debug_layer)
        {
            creation_flag |= D3D11_CREATE_DEVICE_DEBUG;
            debug_layer = true;
        }

        ENSURE_HR(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, creation_flag, featureLevels, UINT(std::size(featureLevels)), D3D11_SDK_VERSION, &m_Device, &featureLevel, &m_Context));

        if (debug_layer)
        {
            bool do_breaks = Cli::has_arg("-d3d-break");
            ComPtr<ID3D11InfoQueue> info_queue;
            m_Device->QueryInterface(IID_PPV_ARGS(&info_queue));
            if (info_queue)
            {
                if (do_breaks)
                {
                    info_queue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, TRUE);
                    info_queue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_WARNING, TRUE);
                }

#if 1 // Filter the warnings out
                D3D11_INFO_QUEUE_FILTER f{};
                f.DenyList.NumSeverities = 1;
                D3D11_MESSAGE_SEVERITY severities[1] = {
                    D3D11_MESSAGE_SEVERITY_WARNING
                };
                f.DenyList.pSeverityList = severities;
                info_queue->AddStorageFilterEntries(&f);
#endif
            }
        }
    }

    HRESULT hr;
    if (!m_WicFactory)
    {
        hr = CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_WicFactory));
        if (FAILED(hr))
        {
            FAILMSG("Create WIC Factory Failed");
        }
    }

    ENSURE_HR(m_Context->QueryInterface(IID_PPV_ARGS(&m_UserDefinedAnnotations)));
}

void Dx11RenderInterface::Shutdown()
{
    // #TODO: Implement warning for leaks
    m_Resources.clear();
    m_SwapChains.clear();
}

GraphicsResourceHandle Dx11RenderInterface::CreateBuffer(BufferDesc const& desc, SubresourceData const* initialData, std::string_view debugName)
{
    ComPtr<ID3D11Buffer> buffer;
    if (initialData && initialData->pSysMem)
    {
        D3D11_SUBRESOURCE_DATA subresourceData = *initialData;
        ENSURE_HR(m_Device->CreateBuffer(&desc, &subresourceData, buffer.GetAddressOf()));
    }
    else
    {
        ENSURE_HR(m_Device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf()));
    }

    Helpers::SetDebugObjectName(buffer.Get(), debugName);

    auto slotH = m_Resources.push(buffer);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_Buffer, slotH.gen, slotH.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateShaderResourceView(GraphicsResourceHandle srcBuffer, SrvDesc const& desc, std::string_view debugName)
{
    ComPtr<ID3D11ShaderResourceView> srv;

    ID3D11Resource* b = GetRawResource(srcBuffer);
    ENSURE_HR(m_Device->CreateShaderResourceView(b, &desc, srv.GetAddressOf()));

    Helpers::SetDebugObjectName(srv.Get(), debugName);

    auto h = m_SRVs.push(srv);

    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_ShaderResourceView, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateShaderResourceView(GraphicsResourceHandle srcBuffer, std::string_view debugName /*= ""*/)
{
    ComPtr<ID3D11ShaderResourceView> srv;

    ID3D11Resource* b = GetRawResource(srcBuffer);
    ENSURE_HR(m_Device->CreateShaderResourceView(b, nullptr, srv.GetAddressOf()));

    Helpers::SetDebugObjectName(srv.Get(), debugName);

    auto h = m_SRVs.push(srv);

    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_ShaderResourceView, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateUnorderedAccessView(GraphicsResourceHandle srcBuffer, UavDesc const& desc, std::string_view debugName)
{
    ComPtr<ID3D11UnorderedAccessView> uav;
    ID3D11Resource* b = GetRawResource(srcBuffer);
    ENSURE_HR(m_Device->CreateUnorderedAccessView(b, &desc, &uav));

    Helpers::SetDebugObjectName(uav.Get(), debugName);

    auto h = m_UAVs.push(uav);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_UnorderedAccessView, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateUnorderedAccessView(GraphicsResourceHandle srcBuffer, std::string_view debugName /*= ""*/)
{
    ComPtr<ID3D11UnorderedAccessView> uav;
    ID3D11Resource* b = GetRawResource(srcBuffer);
    ENSURE_HR(m_Device->CreateUnorderedAccessView(b, nullptr, &uav));

    Helpers::SetDebugObjectName(uav.Get(), debugName);

    auto h = m_UAVs.push(uav);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_UnorderedAccessView, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateDepthStencilView(GraphicsResourceHandle srcBuffer, DsvDesc const& desc, std::string_view debugName /*= ""*/)
{
    ComPtr<ID3D11DepthStencilView> ds;
    ENSURE_HR(m_Device->CreateDepthStencilView(GetRawResource(srcBuffer), &desc, ds.ReleaseAndGetAddressOf()));

    Helpers::SetDebugObjectName(ds.Get(), debugName);

    auto h = m_DSVs.push(ds);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_DepthStencilView, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateInputLayout(InputLayoutDesc inputLayoutElements, void* shaderCode, uint32_t shaderCodeLength)
{
    ComPtr<ID3D11InputLayout> inputLayout;
    ENSURE_HR(m_Device->CreateInputLayout(inputLayoutElements.data(), (UINT)inputLayoutElements.size(), shaderCode, (UINT)shaderCodeLength, &inputLayout));
    auto h = m_InputLayouts.push(inputLayout);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_InputLayout, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateSamplerState(SamplerStateDesc samplerStateDesc, std::string_view name /*= ""*/)
{
    ComPtr<ID3D11SamplerState> ss;
    ENSURE_HR(m_Device->CreateSamplerState(&samplerStateDesc, ss.ReleaseAndGetAddressOf()));
    Helpers::SetDebugObjectName(ss.Get(), name);

    auto h = m_SamplerStates.push(ss);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_SamplerState, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateRasterizerState(RasterizerStateDesc desc, std::string_view name /*= ""*/)
{
    ComPtr<ID3D11RasterizerState> ss;
    ENSURE_HR(m_Device->CreateRasterizerState(&desc, ss.ReleaseAndGetAddressOf()));
    Helpers::SetDebugObjectName(ss.Get(), name);

    auto h = m_RasterizerStates.push(ss);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_RasterizerState, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateBlendState(BlendStateDesc desc, std::string_view name /*= ""*/)
{
    ComPtr<ID3D11BlendState> ss;
    ENSURE_HR(m_Device->CreateBlendState(&desc, ss.ReleaseAndGetAddressOf()));
    Helpers::SetDebugObjectName(ss.Get(), name);

    auto h = m_BlendStates.push(ss);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_BlendState, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateDepthStencilState(DepthStencilDesc desc, std::string_view name /*= ""*/)
{
    ComPtr<ID3D11DepthStencilState> ss;
    ENSURE_HR(m_Device->CreateDepthStencilState(&desc, ss.ReleaseAndGetAddressOf()));
    Helpers::SetDebugObjectName(ss.Get(), name);

    auto h = m_DepthStencilStates.push(ss);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_DepthStencilState, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateTexture(Texture1DDesc const& desc, void* initialData, std::string_view name)
{
    ComPtr<ID3D11Texture1D> res;
    if (initialData != nullptr)
    {
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = initialData;
        ENSURE_HR(m_Device->CreateTexture1D(&desc, &data, &res));
    }
    else
    {
        ENSURE_HR(m_Device->CreateTexture1D(&desc, nullptr, &res));
    }

    ComPtr<ID3D11Resource> genRes;
    res.As<ID3D11Resource>(&genRes);
    Helpers::SetDebugObjectName(genRes.Get(), name);
    auto handle = m_Resources.push(genRes);
    return GraphicsResourceHandle(GRT_Texture, handle.gen, handle.id);
}

GraphicsResourceHandle Dx11RenderInterface::CreateTexture(Texture2DDesc const& desc, void* initialData, std::string_view name)
{
    ComPtr<ID3D11Texture2D> res;
    if (initialData != nullptr)
    {
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = initialData;
        data.SysMemPitch = sizeof(u32) * desc.Width;
        ENSURE_HR(m_Device->CreateTexture2D(&desc, &data, &res));
    }
    else
    {
        ENSURE_HR(m_Device->CreateTexture2D(&desc, nullptr, &res));
    }

    ComPtr<ID3D11Resource> genRes;
    res.As<ID3D11Resource>(&genRes);

    Helpers::SetDebugObjectName(genRes.Get(), name);
    auto handle = m_Resources.push(genRes);
    return GraphicsResourceHandle(GRT_Texture, handle.gen, handle.id);
}

GraphicsResourceHandle Dx11RenderInterface::CreateTexture(Texture3DDesc const& desc, void* initialData, std::string_view name)
{
    ComPtr<ID3D11Texture3D> res;
    if (initialData != nullptr)
    {
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = initialData;
        ENSURE_HR(m_Device->CreateTexture3D(&desc, &data, &res));
    }
    else
    {
        ENSURE_HR(m_Device->CreateTexture3D(&desc, nullptr, &res));
    }

    ComPtr<ID3D11Resource> genRes;
    res.As<ID3D11Resource>(&genRes);
    Helpers::SetDebugObjectName(genRes.Get(), name);
    auto handle = m_Resources.push(genRes);
    return GraphicsResourceHandle(GRT_Texture, handle.gen, handle.id);
}

GraphicsResourceHandle Dx11RenderInterface::CreateRenderTargetView(GraphicsResourceHandle resource, RtvDesc const& desc, std::string_view debugName)
{
    ID3D11Resource* res = GetRawResource(resource);

    ComPtr<ID3D11RenderTargetView> rtv;
    ENSURE_HR(m_Device->CreateRenderTargetView(res, &desc, &rtv));
    Helpers::SetDebugObjectName(rtv.Get(), debugName);

    auto h = m_RTVs.push(rtv);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_RenderTargetView, h.gen, h.id);
    return handle;
}

GraphicsResourceHandle Dx11RenderInterface::CreateRenderTargetView(GraphicsResourceHandle resource, std::string_view debugName)
{
    ID3D11Resource* res = GetRawResource(resource);

    ComPtr<ID3D11RenderTargetView> rtv;
    ENSURE_HR(m_Device->CreateRenderTargetView(res, nullptr, &rtv));
    Helpers::SetDebugObjectName(rtv.Get(), debugName);

    auto h = m_RTVs.push(rtv);
    GraphicsResourceHandle handle = GraphicsResourceHandle(GRT_RenderTargetView, h.gen, h.id);
    return handle;
}

SwapchainHandle Dx11RenderInterface::CreateSwapchain(SwapChainDesc const& desc, std::string_view debugName /*= ""*/)
{
    ComPtr<IDXGISwapChain> swapchain;
    ENSURE_HR(m_Factory->CreateSwapChain(m_Device.Get(), const_cast<SwapChainDesc*>(&desc), &swapchain));
    Helpers::SetDebugObjectName(swapchain.Get(), debugName);

    auto h = m_SwapChains.push(swapchain);
    SwapchainHandle handle = SwapchainHandle(h.gen, h.id);
    return handle;
}

void Dx11RenderInterface::ReleaseSwapchain(SwapchainHandle h)
{
    auto slotHandle = SlotHandle(h.data.id, h.data.gen);
    m_SwapChains.erase(slotHandle);
}

void Dx11RenderInterface::Present(SwapchainHandle swapchainHandle, uint32_t syncInterval, uint32_t flags)
{
    auto slotHandle = SlotHandle(swapchainHandle.data.id, swapchainHandle.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_SwapChains.get(slotHandle);

    swapchain->Present(syncInterval, flags);
}

void Dx11RenderInterface::ResizeSwapchain(SwapchainHandle swapchainHandle, uint32_t w, uint32_t h)
{
    auto slotHandle = SlotHandle(swapchainHandle.data.id, swapchainHandle.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_SwapChains.get(slotHandle);

    DXGI_SWAP_CHAIN_DESC desc{};
    swapchain->GetDesc(&desc);
    swapchain->ResizeBuffers(desc.BufferCount, w, h, desc.BufferDesc.Format, desc.Flags);
}

GraphicsResourceHandle Dx11RenderInterface::GetSwapchainBuffer(SwapchainHandle h, uint32_t buffer)
{
    auto slotHandle = SlotHandle(h.data.id, h.data.gen);
    ComPtr<IDXGISwapChain> swapchain = m_SwapChains.get(slotHandle);
    ASSERT(swapchain);

    ComPtr<IDXGISwapChain3> sc;
    ENSURE_HR(swapchain->QueryInterface<IDXGISwapChain3>(&sc));

    ComPtr<ID3D11Texture2D> tex;
    HRESULT hr = sc->GetBuffer(buffer, IID_PPV_ARGS(&tex));
    ENSURE_HR(hr);

    SlotHandle bufferHandle = m_Resources.push(tex);
    return GraphicsResourceHandle(GRT_Texture, bufferHandle.gen, bufferHandle.id);
}

void Dx11RenderInterface::ReleaseResource(GraphicsResourceHandle& h)
{
    if (!h.IsValid())
        return;

    auto slotHandle = SlotHandle{
        h.data.id, h.data.gen
    };
    switch (h.data.type)
    {
        case GRT_ShaderResourceView:
            m_SRVs.erase(slotHandle);
            break;
        case GRT_UnorderedAccessView:
            m_UAVs.erase(slotHandle);
            break;
        case GRT_InputLayout:
            m_InputLayouts.erase(slotHandle);
            break;
        case GRT_RenderTargetView:
            m_RTVs.erase(slotHandle);
            break;
        case GRT_Texture:
        case GRT_Buffer:
            m_Resources.erase(slotHandle);
            break;
        default:
            ASSERT("Unsupported type!");
            break;
    }
    h = GraphicsResourceHandle::Invalid();
}

void* Dx11RenderContext::Map(GraphicsResourceHandle buffer)
{
    D3D11_MAPPED_SUBRESOURCE resource{};

    ID3D11Buffer* b = owner->GetRawBuffer(buffer);
    ENSURE_HR(m_Context->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &resource));
    return resource.pData;
}

void Dx11RenderContext::Unmap(GraphicsResourceHandle buffer)
{
    ID3D11Buffer* b = owner->GetRawBuffer(buffer);
    m_Context->Unmap(b, 0);
}

void Dx11RenderContext::ClearTargets(GraphicsResourceHandle rtv, GraphicsResourceHandle dsv, float4 color, uint32_t clearFlags, float depth, uint8_t stencil)
{
    float col[4] = { color.x, color.y, color.z, color.w };
    m_Context->ClearRenderTargetView(owner->GetRawResourceAs<ID3D11RenderTargetView>(rtv), col);
    m_Context->ClearDepthStencilView(owner->GetRawResourceAs<ID3D11DepthStencilView>(dsv), clearFlags, depth, stencil);
}

void Dx11RenderContext::SetTarget(GraphicsResourceHandle rtv, GraphicsResourceHandle dsv)
{
    ID3D11RenderTargetView* dx11Rtv = nullptr;
    UINT numViews = 0;
    if (rtv)
    {
        dx11Rtv = owner->GetRawResourceAs<ID3D11RenderTargetView>(rtv);
        numViews = 1;
    }

    ID3D11DepthStencilView* dx11Dsv = nullptr;
    if (dsv)
    {
        dx11Dsv = owner->GetRawResourceAs<ID3D11DepthStencilView>(dsv);
    }
    if (numViews != 0)
    {
        m_Context->OMSetRenderTargets(numViews, &dx11Rtv, dx11Dsv);
    }
    else
    {
        m_Context->OMSetRenderTargets(0, nullptr, dx11Dsv);
    }
}

void Dx11RenderContext::ClearRenderTarget(GraphicsResourceHandle rtv, float4 color)
{
    FLOAT c[4] = { color.r, color.g, color.b, color.a };
    m_Context->ClearRenderTargetView(owner->GetRawResourceAs<ID3D11RenderTargetView>(rtv), c);
}

void Dx11RenderContext::ClearDepthStencil(GraphicsResourceHandle dsv, uint32_t clearFlags, float depth, uint8_t stencil)
{
    ID3D11DepthStencilView* dx11View = owner->GetRawResourceAs<ID3D11DepthStencilView>(dsv);
    ASSERT(dx11View);
    m_Context->ClearDepthStencilView(dx11View, clearFlags, depth, stencil);
}

void Dx11RenderContext::SetShaderResources(ShaderStage stage, uint32_t startSlot, Span<GraphicsResourceHandle> srvs)
{
    ASSERT(srvs.size() < 128);
    ID3D11ShaderResourceView* views[128];
    UINT numViews = std::min((UINT)srvs.size(), (UINT)128);
    for (size_t j = 0; j < numViews; ++j)
    {
        views[j] = owner->GetRawSRV(srvs[j]);
    }

    if ((stage & ShaderStage::Vertex) == ShaderStage::Vertex)
        m_Context->VSSetShaderResources(startSlot, numViews, views);
    if ((stage & ShaderStage::Pixel) == ShaderStage::Pixel)
        m_Context->PSSetShaderResources(startSlot, numViews, views);
    if ((stage & ShaderStage::Compute) == ShaderStage::Compute)
        m_Context->CSSetShaderResources(startSlot, numViews, views);
    if ((stage & ShaderStage::Domain) == ShaderStage::Domain)
        m_Context->DSSetShaderResources(startSlot, numViews, views);
    if ((stage & ShaderStage::Geometry) == ShaderStage::Geometry)
        m_Context->GSSetShaderResources(startSlot, numViews, views);
    if ((stage & ShaderStage::Hull) == ShaderStage::Hull)
        m_Context->HSSetShaderResources(startSlot, numViews, views);
}

void Dx11RenderContext::SetSamplers(ShaderStage stage, uint32_t startSlot, Span<GraphicsResourceHandle> samplers)
{
    ASSERT(samplers.size() < 16);
    ID3D11SamplerState* rawSamplers[16];
    UINT numViews = std::min((UINT)samplers.size(), (UINT)16);
    for (size_t j = 0; j < numViews; ++j)
    {
        rawSamplers[j] = owner->GetRawSampler(samplers[j]);
    }

    if ((stage & ShaderStage::Vertex) == ShaderStage::Vertex)
        m_Context->VSSetSamplers(startSlot, numViews, rawSamplers);
    if ((stage & ShaderStage::Pixel) == ShaderStage::Pixel)
        m_Context->PSSetSamplers(startSlot, numViews, rawSamplers);
    if ((stage & ShaderStage::Compute) == ShaderStage::Compute)
        m_Context->CSSetSamplers(startSlot, numViews, rawSamplers);
    if ((stage & ShaderStage::Domain) == ShaderStage::Domain)
        m_Context->DSSetSamplers(startSlot, numViews, rawSamplers);
    if ((stage & ShaderStage::Geometry) == ShaderStage::Geometry)
        m_Context->GSSetSamplers(startSlot, numViews, rawSamplers);
    if ((stage & ShaderStage::Hull) == ShaderStage::Hull)
        m_Context->HSSetSamplers(startSlot, numViews, rawSamplers);
}

void Dx11RenderContext::SetConstantBuffers(ShaderStage stage, uint32_t startSlot, Span<GraphicsResourceHandle> buffers)
{
    // #TODO: Find max number of buffers
    ASSERT(buffers.size() < 16);
    ID3D11Buffer* rawBuffers[16];
    UINT numViews = std::min((UINT)buffers.size(), (UINT)16);
    for (size_t j = 0; j < numViews; ++j)
    {
        rawBuffers[j] = owner->GetRawBuffer(buffers[j]);
    }

    if ((stage & ShaderStage::Vertex) == ShaderStage::Vertex)
        m_Context->VSSetConstantBuffers(startSlot, numViews, rawBuffers);
    if ((stage & ShaderStage::Pixel) == ShaderStage::Pixel)
        m_Context->PSSetConstantBuffers(startSlot, numViews, rawBuffers);
    if ((stage & ShaderStage::Compute) == ShaderStage::Compute)
        m_Context->CSSetConstantBuffers(startSlot, numViews, rawBuffers);
    if ((stage & ShaderStage::Domain) == ShaderStage::Domain)
        m_Context->DSSetConstantBuffers(startSlot, numViews, rawBuffers);
    if ((stage & ShaderStage::Geometry) == ShaderStage::Geometry)
        m_Context->GSSetConstantBuffers(startSlot, numViews, rawBuffers);
    if ((stage & ShaderStage::Hull) == ShaderStage::Hull)
        m_Context->HSSetConstantBuffers(startSlot, numViews, rawBuffers);
}

void Dx11RenderContext::BeginFrame()
{
    m_Context->ClearState();

    m_PrevRenderState.VS = nullptr;
    m_PrevRenderState.PS = nullptr;
    m_PrevRenderState.InputLayout = GraphicsResourceHandle::Invalid();
    m_PrevRenderState.RS = GraphicsResourceHandle::Invalid();
}

void Dx11RenderContext::EndFrame()
{
}

void Dx11RenderContext::Flush()
{
    m_Context->Flush();
}

void Dx11RenderContext::ExecuteComputeItems(Span<ComputeItem> const& items)
{
    for (ComputeItem const& item : items)
    {
        std::array<ID3D11ShaderResourceView*, 128> srvs = {};
        std::array<ID3D11UnorderedAccessView*, 128> uavs = {};
        std::array<ID3D11Buffer*, 128> cbs = {};

        for (size_t i = 0; i < item.srvs.size(); ++i)
        {
            srvs[i] = owner->GetRawSRV(item.srvs[i]);
        }

        for (size_t i = 0; i < item.uavs.size(); ++i)
        {
            uavs[i] = owner->GetRawUAV(item.uavs[i]);
        }

        for (size_t i = 0; i < item.cbs.size(); ++i)
        {
            cbs[i] = owner->GetRawBuffer(item.cbs[i]);
        }

        m_Context->CSSetUnorderedAccessViews(0, (UINT)item.uavs.size(), uavs.data(), nullptr);
        m_Context->CSSetConstantBuffers(0, (UINT)item.cbs.size(), cbs.data());
        m_Context->CSSetShaderResources(0, (UINT)item.srvs.size(), srvs.data());
        m_Context->CSSetShader(item.shader, nullptr, 0);
        m_Context->Dispatch(item.dispatchX, item.dispatchY, item.dispatchZ);
    }

    m_Context->CSSetUnorderedAccessViews(0, 0, nullptr, nullptr);
    m_Context->CSSetShaderResources(0, 0, nullptr);
    m_Context->CSSetConstantBuffers(0, 0, nullptr);
}

thread_local static std::wstring sTmpString = std::wstring();
void Dx11RenderContext::DebugBeginEvent(std::string_view name)
{
    sTmpString = std::wstring(name.begin(), name.end());
    owner->m_UserDefinedAnnotations->BeginEvent(sTmpString.c_str());
}

void Dx11RenderContext::DebugEndEvent()
{
    owner->m_UserDefinedAnnotations->EndEvent();
}

void Dx11RenderContext::DebugSetMarker(std::string_view name)
{
    sTmpString = std::wstring(name.begin(), name.end());
    owner->m_UserDefinedAnnotations->SetMarker(sTmpString.c_str());
}
