#include "engine.pch.h"
#include "ConstantBuffer.h"

#include "Graphics/DescriptorBindings.h"
#include "Graphics/GpuDevice.h"
#include "core/GlobalContext.h"

std::unique_ptr<ConstantBuffer> ConstantBuffer::create(u32 size)
{
    return std::make_unique<ConstantBuffer>(size);
}

ConstantBuffer::ConstantBuffer(u32 size)
  : m_size(size)
{
    ASSERT(size > 0);
}

void* ConstantBuffer::map()
{
    allocate();
    return m_current.cpu;
}

void ConstantBuffer::unmap()
{
    // Nothing to do: the ring is persistently mapped and the allocation is already current.
}

void ConstantBuffer::bind(Graphics::DescriptorBindings& bindings, u32 slot) const
{
    bindings.cb(slot, m_current);
}

void ConstantBuffer::allocate()
{
    Graphics::GpuDevice* device = get_gpu_device();
    ASSERT(device);
    m_current = device->frame().allocate_constants(m_size);
}
