#pragma once

#include "GPUBuffer.h"
#include "gfx/rhi.h"

#include <string_view>

// Storage buffers (StructuredBuffer<uint> / RWStructuredBuffer<uint> in the shaders). Both classes are device-local
// unless cpu_write is set, in which case the memory is host-visible and persistently mapped.
//
// The buffer is bound with DescriptorBindings::srv(slot, buffer) or uav(slot, buffer). It has storage usage, so
// it can be used as either.
//
// Lifetime: the handle goes through FrameResources::defer_release when the wrapper is destroyed, so it is safe to
// destroy while the GPU still uses it. Create and destroy these on the main thread (or the graphics thread) while the
// GpuDevice is alive.
//
// cpu_write buffers are not double-buffered. Writing one while the GPU reads the previous frame is a race, so a
// per-frame CPU-written buffer needs one copy per frame slot. Nothing does that yet.

class GPUByteBuffer final : public IGPUBuffer
{
public:
    // `debug_name` must be a string literal (or otherwise null-terminated): the RHI reads it with .data().
    // With `initial_data` (buffer_size_bytes bytes) the contents are copied at creation, and uploaded on the graphics
    // thread at the start of the next frame unless cpu_write is set.
    static std::unique_ptr<GPUByteBuffer> create(size_t buffer_size_bytes, bool cpu_write = false, void const* initial_data = nullptr, std::string_view debug_name = "GPU Byte Buffer");

    GPUByteBuffer() = default;
    ~GPUByteBuffer() override;

    GPUByteBuffer(GPUByteBuffer const&) = delete;
    GPUByteBuffer& operator=(GPUByteBuffer const&) = delete;

    gfx::BufferHandle const& get_buffer() const { return m_buffer; }

    void* map() override;
    void unmap() override;

private:
    gfx::BufferHandle m_buffer;
    size_t m_size_bytes = 0;
    bool m_is_cpu_write = false;
};

class GPUStructuredBuffer final : public IGPUBuffer
{
public:
    // `debug_name` must be a string literal (see GPUByteBuffer::create).
    static std::unique_ptr<GPUStructuredBuffer> create(size_t struct_size_bytes, size_t element_count, bool cpu_write = false, void const* initial_data = nullptr, std::string_view debug_name = "GPU Structured Buffer");

    GPUStructuredBuffer() = default;
    ~GPUStructuredBuffer() override;

    GPUStructuredBuffer(GPUStructuredBuffer const&) = delete;
    GPUStructuredBuffer& operator=(GPUStructuredBuffer const&) = delete;

    gfx::BufferHandle const& get_buffer() const { return m_buffer; }

    void* map() override;
    void unmap() override;

private:
    gfx::BufferHandle m_buffer;
    size_t m_size_bytes = 0;
    bool m_is_cpu_write = false;
};

// Maps a buffer for CPU writes for the lifetime of this object.
class ScopedBufferAccess final
{
public:
    explicit ScopedBufferAccess(IGPUBuffer* buffer)
      : m_buffer(buffer)
      , m_ptr(buffer->map())
    {
    }

    ~ScopedBufferAccess()
    {
        m_buffer->unmap();
    }

    ScopedBufferAccess(ScopedBufferAccess const&) = delete;
    ScopedBufferAccess& operator=(ScopedBufferAccess const&) = delete;

    void* get_ptr() const { return m_ptr; }

private:
    IGPUBuffer* m_buffer = nullptr;
    void* m_ptr = nullptr;
};
