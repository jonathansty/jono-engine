#pragma once

// Common interface for CPU-writable engine buffers. Map/unmap is only for buffers created with cpu_write; ConstantBuffer
// maps a fresh slice of the per-frame constant ring each time (see ConstantBuffer.h).
struct IGPUBuffer
{
    virtual ~IGPUBuffer() = default;

    virtual void* map() = 0;
    virtual void unmap() = 0;
};
