#include "engine.pch.h"
#include "StructuredBuffer.h"

#include "Graphics/FrameResources.h"
#include "Graphics/GpuDevice.h"
#include "core/GlobalContext.h"
#include "core/Logging.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace
{

// Creates a storage buffer of `size` bytes. Returns nullptr if the RHI could not create it.
gfx::BufferHandle create_storage_buffer(u64 size, bool cpu_write, void const* initial_data, std::string_view debug_name)
{
    gfx::BufferDesc desc{
        .debug_name = debug_name,
        .size = std::max<u64>(size, 1),
        .usage_flags = gfx::BufferUsageBits::StorageBuffer | gfx::BufferUsageBits::TransferDst,
        .allocation_flags = cpu_write ? gfx::BufferAllocationBits::HostAccessSequentialWrite | gfx::BufferAllocationBits::CreateMapped
                                      : gfx::BufferAllocationBits::None,
    };

    gfx::BufferHandle buffer = gfx::RHI::get()->create_buffer(desc);
    if (!buffer)
    {
        LOG_ERROR(Graphics, "Failed to create a storage buffer '{}' ({} bytes)", debug_name, size);
        return nullptr;
    }

    if (initial_data)
    {
        if (cpu_write)
        {
            // Host-visible: copy straight into the mapped memory.
            std::memcpy(gfx::RHI::get()->get_mapped_ptr(buffer), initial_data, size);
            gfx::RHI::get()->flush_mapped_memory(buffer, 0, size);
        }
        else
        {
            // Device-local: the closure owns a copy and uploads it on the graphics thread at the start of the next frame.
            std::vector<u8> copy(size);
            std::memcpy(copy.data(), initial_data, size);
            Graphics::GpuDevice* device = get_gpu_device();
            ASSERT(device);
            device->frame().enqueue_upload([buffer, copy = std::move(copy)](Graphics::UploadContext& upload) {
                upload.upload_buffer(buffer, 0, copy.data(), copy.size());
            });
        }
    }

    return buffer;
}

// Hands the handle to FrameResources so the GPU finishes using it before it is destroyed.
void release_buffer(gfx::BufferHandle& buffer)
{
    if (!buffer)
    {
        return;
    }
    if (Graphics::GpuDevice* device = get_gpu_device())
    {
        device->frame().defer_release(std::move(buffer));
    }
    buffer = nullptr;
}

} // namespace

// GPUByteBuffer

std::unique_ptr<GPUByteBuffer> GPUByteBuffer::create(size_t buffer_size_bytes, bool cpu_write, void const* initial_data, std::string_view debug_name)
{
    gfx::BufferHandle buffer = create_storage_buffer(buffer_size_bytes, cpu_write, initial_data, debug_name);
    if (!buffer)
    {
        return nullptr;
    }

    std::unique_ptr<GPUByteBuffer> result = std::make_unique<GPUByteBuffer>();
    result->m_buffer = std::move(buffer);
    result->m_size_bytes = buffer_size_bytes;
    result->m_is_cpu_write = cpu_write;
    return result;
}

GPUByteBuffer::~GPUByteBuffer()
{
    release_buffer(m_buffer);
}

void* GPUByteBuffer::map()
{
    ASSERT(m_is_cpu_write);
    return gfx::RHI::get()->get_mapped_ptr(m_buffer);
}

void GPUByteBuffer::unmap()
{
    if (m_is_cpu_write)
    {
        gfx::RHI::get()->flush_mapped_memory(m_buffer, 0, m_size_bytes);
    }
}

// GPUStructuredBuffer

std::unique_ptr<GPUStructuredBuffer> GPUStructuredBuffer::create(size_t struct_size_bytes, size_t element_count, bool cpu_write, void const* initial_data, std::string_view debug_name)
{
    size_t const size_bytes = struct_size_bytes * element_count;
    gfx::BufferHandle buffer = create_storage_buffer(size_bytes, cpu_write, initial_data, debug_name);
    if (!buffer)
    {
        return nullptr;
    }

    std::unique_ptr<GPUStructuredBuffer> result = std::make_unique<GPUStructuredBuffer>();
    result->m_buffer = std::move(buffer);
    result->m_size_bytes = size_bytes;
    result->m_is_cpu_write = cpu_write;
    return result;
}

GPUStructuredBuffer::~GPUStructuredBuffer()
{
    release_buffer(m_buffer);
}

void* GPUStructuredBuffer::map()
{
    ASSERT(m_is_cpu_write);
    return gfx::RHI::get()->get_mapped_ptr(m_buffer);
}

void GPUStructuredBuffer::unmap()
{
    if (m_is_cpu_write)
    {
        gfx::RHI::get()->flush_mapped_memory(m_buffer, 0, m_size_bytes);
    }
}
