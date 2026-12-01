#pragma once

#include "Graphics/GraphicsResourceHandle.h"
#include "Graphics/RenderInterface.h"

enum class BufferUsage
{
    Default,
    Dynamic,
    Staging,
    Immutable
};

struct IGPUBuffer
{
    virtual ~IGPUBuffer() = default;

    virtual void* map(RenderContext& ctx) = 0;
    virtual void unmap(RenderContext& ctx) = 0;

    virtual GraphicsResourceHandle get_buffer() = 0;

    virtual GraphicsResourceHandle const& get_srv() const
    {
        FAILMSG("GPU Buffer does not support SRVs");
        return GraphicsResourceHandle::invalid();
    }

    virtual GraphicsResourceHandle const& get_uav() const
    {
        FAILMSG("GPU Buffer does not support UAVs");
        return GraphicsResourceHandle::invalid();
    }
};
