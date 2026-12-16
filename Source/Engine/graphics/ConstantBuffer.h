#pragma once

#include "GPUBuffer.h"
#include "Graphics/FrameResources.h"

namespace Graphics
{
class DescriptorBindings;
}

// Per-frame constant data. This is not a persistent GPU object: every write() (or map()) takes a new slice of this
// frame's constant ring (FrameResources::allocate_constants) and keeps it as the current allocation until the next
// write. Bind the current allocation with bind() before the draw that reads it. Graphics thread only, and the
// allocation must not be used after the frame ends.
//
// Typical use:
//     cb->write(model_cb);           // allocate + copy
//     cb->bind(bindings, 2);         // b2, flushed with the draw
class ConstantBuffer final : public IGPUBuffer
{
public:
    // `size` is the largest value that will be written (bytes). The ring aligns each slice itself.
    static std::unique_ptr<ConstantBuffer> create(u32 size);

    explicit ConstantBuffer(u32 size);

    ConstantBuffer(ConstantBuffer const&) = delete;
    ConstantBuffer& operator=(ConstantBuffer const&) = delete;

    u32 get_size() const { return m_size; }

    // Allocates a slice, copies `value` into it and makes it current. T must be the exact cbuffer mirror.
    template <typename T>
    void write(T const& value)
    {
        ASSERT(sizeof(T) <= m_size);
        allocate();
        if (m_current.cpu)
        {
            m_current.write(value);
        }
    }

    // Allocates a slice and returns its CPU pointer (used by ScopedBufferAccess to fill memory in place).
    void* map() override;
    void unmap() override;

    // The slice written most recently. Empty before the first write, or after the ring ran out this frame.
    Graphics::ConstantAllocation const& get_allocation() const { return m_current; }

    // Records the current allocation as constant buffer `slot` (a shader register number, b0..b3) on `bindings`.
    void bind(Graphics::DescriptorBindings& bindings, u32 slot) const;

private:
    // Graphics thread. Replaces m_current with a new slice from the frame's constant ring.
    void allocate();

    u32 m_size = 0;
    Graphics::ConstantAllocation m_current;
};
using ConstantBufferRef = std::shared_ptr<ConstantBuffer>;
