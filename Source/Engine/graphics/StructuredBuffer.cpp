#include "engine.pch.h"
#include "StructuredBuffer.h"

#include "Graphics.h"

std::unique_ptr<GPUByteBuffer> GPUByteBuffer::create(RenderInterface* device, size_t buffer_size_bytes, bool cpu_write, BufferUsage buffer_usage)
{
    // #TODO: Expose bind flags as an API to create srv or uav
    u32 bind_flags = D3D11_BIND_SHADER_RESOURCE;
    if (!cpu_write)
    {
        bind_flags |= D3D11_BIND_UNORDERED_ACCESS;
    }

    D3D11_USAGE usage = D3D11_USAGE_DEFAULT;
    switch (buffer_usage)
    {
        case BufferUsage::Dynamic:
            usage = D3D11_USAGE_DYNAMIC;
            break;
        case BufferUsage::Staging:
            usage = D3D11_USAGE_STAGING;
            break;
        case BufferUsage::Immutable:
            usage = D3D11_USAGE_IMMUTABLE;
            break;
    }

    u32 write_flags = 0;
    if (cpu_write)
    {
        write_flags |= D3D11_CPU_ACCESS_WRITE;
    }

    CD3D11_BUFFER_DESC desc = CD3D11_BUFFER_DESC(static_cast<UINT>(buffer_size_bytes), bind_flags, usage, write_flags, 0);

    std::unique_ptr<GPUByteBuffer> result = std::make_unique<GPUByteBuffer>();
    result->m_buffer = device->create_buffer(desc, nullptr);

    if (bind_flags & D3D11_BIND_SHADER_RESOURCE)
    {
        CD3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
        srv_desc.Format = DXGI_FORMAT_R32_UINT;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srv_desc.Buffer.FirstElement = 0;
        srv_desc.Buffer.NumElements = static_cast<UINT>(buffer_size_bytes / sizeof(u32));
        result->m_srv = device->create_shader_resource_view(result->m_buffer, srv_desc);
    }

    if (bind_flags & D3D11_BIND_UNORDERED_ACCESS)
    {
        // Can not support UAV with cpu write enabled
        ASSERT(!cpu_write);

        CD3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc{};
        uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        uav_desc.Format = DXGI_FORMAT_R32_UINT;
        uav_desc.Buffer.FirstElement = 0;
        uav_desc.Buffer.NumElements = static_cast<UINT>(buffer_size_bytes / sizeof(u32));
        result->m_uav = device->create_unordered_access_view(result->m_buffer, uav_desc);
    }

    return result;
}

void* GPUByteBuffer::map(RenderContext& ctx)
{
    // ctx->Map(m_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m_mapped);
    return m_mapped.pData;
}

void GPUByteBuffer::unmap(RenderContext& ctx)
{
    // ctx->Unmap(m_buffer.Get(), 0);
    m_mapped = {};
}

std::unique_ptr<GPUStructuredBuffer> GPUStructuredBuffer::create(RenderInterface* device, size_t struct_size_bytes, size_t element_count, bool cpu_write, BufferUsage buffer_usage)
{
    // #TODO: Expose bind flags as an API to create srv or uav
    u32 bind_flags = D3D11_BIND_SHADER_RESOURCE;
    if (!cpu_write)
    {
        bind_flags |= D3D11_BIND_UNORDERED_ACCESS;
    }

    D3D11_USAGE usage = D3D11_USAGE_DEFAULT;
    switch (buffer_usage)
    {
        case BufferUsage::Dynamic:
            usage = D3D11_USAGE_DYNAMIC;
            break;
        case BufferUsage::Staging:
            usage = D3D11_USAGE_STAGING;
            break;
        case BufferUsage::Immutable:
            usage = D3D11_USAGE_IMMUTABLE;
            break;
    }

    u32 write_flags = 0;
    if (cpu_write)
    {
        write_flags |= D3D11_CPU_ACCESS_WRITE;
    }

    CD3D11_BUFFER_DESC desc = CD3D11_BUFFER_DESC(static_cast<UINT>(struct_size_bytes * element_count), bind_flags, usage, write_flags, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, static_cast<UINT>(struct_size_bytes));

    std::unique_ptr<GPUStructuredBuffer> result = std::make_unique<GPUStructuredBuffer>();
    result->m_buffer = device->create_buffer(desc, nullptr);

    if (bind_flags & D3D11_BIND_SHADER_RESOURCE)
    {
        CD3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
        srv_desc.Format = DXGI_FORMAT_UNKNOWN;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srv_desc.Buffer.FirstElement = 0;
        srv_desc.Buffer.NumElements = static_cast<UINT>(element_count);
        result->m_srv = device->create_shader_resource_view(result->m_buffer, srv_desc);
    }

    if (bind_flags & D3D11_BIND_UNORDERED_ACCESS)
    {
        // Can not support UAV with cpu write enabled
        ASSERT(!cpu_write);

        CD3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc{};
        uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        uav_desc.Buffer.FirstElement = 0;
        uav_desc.Buffer.NumElements = static_cast<UINT>(element_count);
        result->m_srv = device->create_unordered_access_view(result->m_buffer, uav_desc);
    }

    return result;
}

void* GPUStructuredBuffer::map(RenderContext& ctx)
{
    // ctx->Map(m_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m_mapped);
    return m_mapped.pData;
}

void GPUStructuredBuffer::unmap(RenderContext& ctx)
{
    // ctx->Unmap(m_buffer.Get(), 0);
    m_mapped = {};
}
