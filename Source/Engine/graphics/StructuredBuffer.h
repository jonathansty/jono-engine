#pragma once

#include "GPUBuffer.h"
#include "Graphics/RenderInterface.h"

class GPUByteBuffer final : public IGPUBuffer
{
public:
    GPUByteBuffer() = default;
    ~GPUByteBuffer() override = default;

    GPUByteBuffer(GPUByteBuffer const&) = delete;
    GPUByteBuffer& operator=(GPUByteBuffer const&) = delete;

    static std::unique_ptr<GPUByteBuffer> create(RenderInterface* device, size_t buffer_size_bytes, bool cpu_write = false, BufferUsage usage = BufferUsage::Default);

    GraphicsResourceHandle get_buffer() override { return m_buffer; }

    void* map(RenderContext& ctx) override;
    void unmap(RenderContext& ctx) override;

    GraphicsResourceHandle const& get_srv() const override { return m_srv; }
    GraphicsResourceHandle const& get_uav() const override { return m_uav; }

private:
    D3D11_MAPPED_SUBRESOURCE m_mapped{};

    GraphicsResourceHandle m_buffer;
    GraphicsResourceHandle m_srv;
    GraphicsResourceHandle m_uav;

    size_t m_size_bytes = 0;
};

class GPUStructuredBuffer final : public IGPUBuffer
{
public:
    GPUStructuredBuffer() = default;
    ~GPUStructuredBuffer() override = default;

    GPUStructuredBuffer(GPUStructuredBuffer const&) = delete;
    GPUStructuredBuffer& operator=(GPUStructuredBuffer const&) = delete;

    static std::unique_ptr<GPUStructuredBuffer> create(RenderInterface* device, size_t struct_size_bytes, size_t element_count, bool cpu_write = false, BufferUsage usage = BufferUsage::Default);

    GraphicsResourceHandle get_buffer() override { return m_buffer; }

    void* map(RenderContext& ctx) override;
    void unmap(RenderContext& ctx) override;

    GraphicsResourceHandle const& get_srv() const override { return m_srv; }
    GraphicsResourceHandle const& get_uav() const override { return m_uav; }

private:
    D3D11_MAPPED_SUBRESOURCE m_mapped{};

    GraphicsResourceHandle m_buffer;
    GraphicsResourceHandle m_srv;
    GraphicsResourceHandle m_uav;

    size_t m_size_bytes = 0;
    size_t m_struct_size_bytes = 0;
};

class ScopedBufferAccess final
{
public:
    explicit ScopedBufferAccess(RenderContext& ctx, IGPUBuffer* buffer)
      : m_ptr(buffer->map(ctx))
      , m_buffer(buffer)
      , m_ctx(ctx)
    {
    }

    ~ScopedBufferAccess()
    {
        m_buffer->unmap(m_ctx);
    }

    ScopedBufferAccess(ScopedBufferAccess const&) = delete;
    ScopedBufferAccess& operator=(ScopedBufferAccess const&) = delete;

    void* get_ptr() const { return m_ptr; }

private:
    void* m_ptr = nullptr;

    IGPUBuffer* m_buffer = nullptr;
    RenderContext& m_ctx;
};