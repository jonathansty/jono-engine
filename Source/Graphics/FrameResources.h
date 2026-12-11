#pragma once

// T3.0 design (vulkan-port-plan.md). Implemented in T3.2 (FrameResources.cpp).
//
// Three things D3D11 hid from us, which the engine now does itself:
//
// 1. Constant buffer memory per frame (ConstantRing).
//    D3D11 Map(WRITE_DISCARD) gave fresh memory every time. In Vulkan the GPU may still read last frame's constants
//    while the CPU writes this frame's. Each frame in flight gets its own slice of one persistently mapped,
//    host-visible buffer; allocations are a bump of an offset and the slice is reused once that frame's GPU work is
//    done. The allocation is bound with a PushDescriptorWrite (buffer + offset + range).
//
// 2. Deferred release (defer_release).
//    Handles are shared_ptrs and the Vulkan object is destroyed when the last reference goes. If that happens while a
//    submitted frame still uses it (e.g. a material is unloaded on the main thread), the GPU reads freed memory.
//    Every engine wrapper (Texture, buffers, Model) hands its handles to defer_release() in its destructor instead,
//    and they are dropped g_maxFramesInFlight frames later.
//
// 3. Uploads from loader threads (UploadQueue).
//    The RHI is not thread-safe (one current command buffer; RHI::upload blocks and records its own commands).
//    Loaders run on enkiTS worker threads. They enqueue a closure; the graphics thread runs all queued closures
//    at the start of the next frame, before any pass, where they may create resources and record copies.
//
// Frame flow on the graphics thread (GpuDevice::begin_frame / end_frame):
//     begin_frame(): wait for the submit of this frame slot from g_maxFramesInFlight frames ago,
//                    release that slot's deferred handles, reset that slot's constant ring slice,
//                    run the upload queue (recording into the frame's command buffer).
//     ... passes ...
//     end_frame(submit_handle): remember the submit for this slot.

#include "gfx/rhi.h"

#include <array>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace Graphics
{

class ImageStateTracker;

// A piece of the per-frame constant ring. Valid until the same frame slot comes around again: write it, bind it,
// draw. Never keep it across frames.
struct ConstantAllocation
{
    gfx::BufferHandle buffer; // The ring buffer (shared by all allocations)
    u64 offset = 0;           // Aligned to DeviceProperties::min_uniform_buffer_offset_alignment
    u64 size = 0;
    void* cpu = nullptr;      // Mapped pointer to write the constants to

    // Copies `value` into the allocation. T must be the exact HLSL/Slang cbuffer mirror (see Renderer.h *CB structs).
    template <typename T>
    void write(T const& value) const
    {
        ASSERT(sizeof(T) <= size);
        memcpy(cpu, &value, sizeof(T));
    }

    // The descriptor write that binds this allocation as a constant buffer at `binding` (a Bindings::cb() slot).
    gfx::PushDescriptorWrite as_descriptor(u32 binding) const;
};

// Context handed to upload closures. Graphics thread, inside begin_frame, before any pass.
struct UploadContext
{
    gfx::ICommandBuffer& cmd;
    ImageStateTracker& images;

    // Staging memory for this frame, from a separate per-frame ring (like ConstantRing but TransferSrc usage).
    // Large uploads that don't fit fall back to a dedicated staging buffer released through defer_release.
    struct Staging
    {
        gfx::BufferHandle buffer;
        u64 offset = 0;
        void* cpu = nullptr;
    };
    Staging allocate_staging(u64 size, u64 alignment = 16);

    // Helpers that do staging + copy + barriers. They leave images in ShaderReadOnlyOptimal (tracked) and buffers
    // ready for vertex/index/shader reads.
    void upload_image(gfx::ImageHandle const& image, u32 mip, u32 layer, void const* data, u64 size);
    void upload_buffer(gfx::BufferHandle const& buffer, u64 offset, void const* data, u64 size);

    class FrameResources& frame;
};

class FrameResources final
{
public:
    // Bytes per frame slot. 4 MiB of constants per frame is far more than a frame uses today (a ModelCB is 208 bytes,
    // ~5000 draws per frame fit with 256-byte alignment). Running out asserts in debug and logs + returns an empty
    // allocation in release.
    static constexpr u64 c_constant_ring_size = 4 * 1024 * 1024;
    static constexpr u64 c_staging_ring_size = 32 * 1024 * 1024;

    void init(ImageStateTracker& images);
    // Waits for the GPU and releases everything, including all deferred handles.
    void deinit();

    // Graphics thread. See the frame flow at the top of this file. Returns the frame slot (0..g_maxFramesInFlight-1).
    u32 begin_frame(gfx::ICommandBuffer& cmd);
    void end_frame(gfx::SubmitHandle submit);

    // Graphics thread.
    ConstantAllocation allocate_constants(u64 size);
    template <typename T>
    ConstantAllocation push_constants(T const& value)
    {
        ConstantAllocation alloc = allocate_constants(sizeof(T));
        alloc.write(value);
        return alloc;
    }

    // Any thread. Keeps the handle alive until the GPU can no longer use it. Images are also removed from the
    // ImageStateTracker at the moment they are really dropped.
    void defer_release(gfx::ImageHandle image);
    void defer_release(gfx::BufferHandle buffer);
    void defer_release(gfx::PipelineHandle pipeline);

    // Any thread. Runs `work` on the graphics thread at the start of the next frame. The closure owns whatever it
    // captures; the loader marks its resource as ready from inside the closure (e.g. an atomic flag), and render code
    // skips resources that aren't ready yet (Texture falls back to its default, Model is not finalised).
    void enqueue_upload(std::function<void(UploadContext&)> work);

    u64 get_frame_number() const { return m_frame_number; }

private:
    struct Slot
    {
        gfx::SubmitHandle submit;
        std::vector<std::shared_ptr<void>> deferred; // guarded by m_deferred_cs
        u64 constants_used = 0;
        u64 staging_used = 0;
    };

    ImageStateTracker* m_images = nullptr;

    std::array<Slot, g_maxFramesInFlight> m_slots{};
    u32 m_slot = 0;
    u64 m_frame_number = 0;

    gfx::BufferHandle m_constant_ring; // g_maxFramesInFlight * c_constant_ring_size, mapped
    gfx::BufferHandle m_staging_ring;  // g_maxFramesInFlight * c_staging_ring_size, mapped
    u8* m_constant_cpu = nullptr;
    u8* m_staging_cpu = nullptr;

    std::mutex m_deferred_cs;
    std::mutex m_upload_cs;
    std::vector<std::function<void(UploadContext&)>> m_uploads; // guarded by m_upload_cs

    friend struct UploadContext;
};

} // namespace Graphics
