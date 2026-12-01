#pragma once

#include "GPUBuffer.h"
#include "Graphics/RenderInterface.h"

class ConstantBuffer final : public IGPUBuffer
{
public:
    static std::unique_ptr<ConstantBuffer> create(RenderInterface* device, u32 size, bool cpu_write = false, BufferUsage usage = BufferUsage::Default, void* initial_data = nullptr);

    ConstantBuffer() = default;
    ~ConstantBuffer() override = default;

    ConstantBuffer(ConstantBuffer const&) = delete;
    ConstantBuffer& operator=(ConstantBuffer const&) = delete;

    GraphicsResourceHandle get_buffer() override { return m_resource; }

    void* map(RenderContext& ctx) override;
    void unmap(RenderContext& ctx) override;

private:
    GraphicsResourceHandle m_resource;
    u32 m_size = 0;
    bool m_cpu_writeable = false;
    BufferUsage m_usage = BufferUsage::Default;
};
using ConstantBufferRef = std::shared_ptr<ConstantBuffer>;
