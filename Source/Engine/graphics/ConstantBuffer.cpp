#include "engine.pch.h"
#include "ConstantBuffer.h"

#include "core/Logging.h"
#include "Graphics/RenderInterface.h"

std::unique_ptr<ConstantBuffer> ConstantBuffer::create(RenderInterface* device, u32 size, bool cpu_write /*= false*/, BufferUsage usage /*= BufferUsage::Default*/, void* initial_data /*= nullptr*/)
{
    std::unique_ptr<ConstantBuffer> result = std::make_unique<ConstantBuffer>();

    D3D11_BUFFER_DESC buff{};
    buff.ByteWidth = (1 + (size - 1) / 16) * 16;
    buff.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

    if (cpu_write)
    {
        buff.CPUAccessFlags |= D3D11_CPU_ACCESS_WRITE;
    }

    buff.Usage = D3D11_USAGE_DEFAULT;
    switch (usage)
    {
        case BufferUsage::Dynamic:
            buff.Usage = D3D11_USAGE_DYNAMIC;
            break;
        case BufferUsage::Staging:
            buff.Usage = D3D11_USAGE_STAGING;
            break;
        case BufferUsage::Immutable:
            buff.Usage = D3D11_USAGE_IMMUTABLE;
            break;
    }
    buff.StructureByteStride = 0;
    buff.MiscFlags = 0;

    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = initial_data;
    data.SysMemPitch = size;

    GraphicsResourceHandle buffer_handle = device->create_buffer(buff, &data);
    if (!buffer_handle.is_valid())
    {
        LOG_ERROR(Graphics, "Failed to create a buffer ");
        return nullptr;
    }

    result->m_resource = buffer_handle;
    result->m_size = buff.ByteWidth;
    result->m_cpu_writeable = cpu_write;
    result->m_usage = usage;

    return result;
}

void* ConstantBuffer::map(RenderContext& ctx)
{
    return ctx.map(m_resource);
}

void ConstantBuffer::unmap(RenderContext& ctx)
{
    ctx.unmap(m_resource);
}
