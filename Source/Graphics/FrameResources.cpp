#include "graphics.pch.h"
#include "FrameResources.h"

#include "ImageStateTracker.h"
#include "core/Logging.h"

#include <algorithm>
#include <cstring>

namespace Graphics
{

namespace
{

u64 align_up(u64 value, u64 alignment)
{
    return (value + alignment - 1) / alignment * alignment;
}

// Keeps an image alive until the slot is released, then drops it and the tracker's entry for it.
struct DeferredImage
{
    gfx::ImageHandle image;
    ImageStateTracker* tracker = nullptr;

    DeferredImage(gfx::ImageHandle image_in, ImageStateTracker* tracker_in) : image(std::move(image_in)), tracker(tracker_in) {}
    DeferredImage(DeferredImage const&) = delete;
    DeferredImage& operator=(DeferredImage const&) = delete;

    ~DeferredImage()
    {
        // Only forget the layout if this was the last reference; otherwise the image lives on and its state stays valid.
        if (tracker && image && image.use_count() == 1)
        {
            tracker->forget(image.get());
        }
    }
};

struct DeferredPipeline
{
    gfx::PipelineHandle pipeline;
    explicit DeferredPipeline(gfx::PipelineHandle pipeline_in) : pipeline(std::move(pipeline_in)) {}
    DeferredPipeline(DeferredPipeline const&) = delete;
    DeferredPipeline& operator=(DeferredPipeline const&) = delete;
    ~DeferredPipeline()
    {
        if (gfx::g_RHI && pipeline)
        {
            gfx::g_RHI->destroy(pipeline);
        }
    }
};

} // namespace

gfx::PushDescriptorWrite ConstantAllocation::as_descriptor(u32 binding) const
{
    gfx::PushDescriptorWrite write;
    write.binding = binding;
    write.type = gfx::BindGroupType::UniformBuffer;
    write.buffer = buffer;
    write.buffer_offset = offset;
    write.buffer_range = size;
    return write;
}

void FrameResources::init(ImageStateTracker& images)
{
    ASSERT(gfx::g_RHI);
    m_images = &images;

    m_slots = {};
    m_slot = 0;
    m_frame_number = 0;

    m_constant_ring = gfx::g_RHI->create_buffer(gfx::BufferDesc{
        .debug_name = "ConstantRing",
        .size = c_constant_ring_size * g_maxFramesInFlight,
        .usage_flags = gfx::BufferUsageBits::UniformBuffer,
        .allocation_flags = gfx::BufferAllocationBits::HostAccessSequentialWrite | gfx::BufferAllocationBits::CreateMapped,
    });
    m_staging_ring = gfx::g_RHI->create_buffer(gfx::BufferDesc{
        .debug_name = "StagingRing",
        .size = c_staging_ring_size * g_maxFramesInFlight,
        .usage_flags = gfx::BufferUsageBits::TransferSrc,
        .allocation_flags = gfx::BufferAllocationBits::HostAccessSequentialWrite | gfx::BufferAllocationBits::CreateMapped,
    });

    m_constant_cpu = static_cast<u8*>(gfx::g_RHI->get_mapped_ptr(m_constant_ring));
    m_staging_cpu = static_cast<u8*>(gfx::g_RHI->get_mapped_ptr(m_staging_ring));
    ASSERT(m_constant_cpu && m_staging_cpu);
}

void FrameResources::deinit()
{
    if (gfx::g_RHI)
    {
        gfx::g_RHI->wait_idle();
    }

    // Drop uploads that never ran (their captures release outside the lock).
    std::vector<std::function<void(UploadContext&)>> uploads;
    {
        std::lock_guard lock(m_upload_cs);
        uploads.swap(m_uploads);
    }
    uploads.clear();

    // Release deferred handles slot by slot. Destructors may call defer_release again, so loop until empty.
    for (;;)
    {
        std::vector<std::shared_ptr<void>> released;
        {
            std::lock_guard lock(m_deferred_cs);
            for (Slot& slot : m_slots)
            {
                released.insert(released.end(), std::make_move_iterator(slot.deferred.begin()), std::make_move_iterator(slot.deferred.end()));
                slot.deferred.clear();
            }
        }
        if (released.empty())
        {
            break;
        }
        released.clear();
    }

    m_constant_ring.reset();
    m_staging_ring.reset();
    m_constant_cpu = nullptr;
    m_staging_cpu = nullptr;
    m_slots = {};
    m_images = nullptr;
}

u32 FrameResources::begin_frame(gfx::ICommandBuffer& cmd)
{
    JONO_EVENT();

    u32 const slot_index = static_cast<u32>(m_frame_number % g_maxFramesInFlight);
    Slot& slot = m_slots[slot_index];

    // The GPU is done with everything this slot recorded g_maxFramesInFlight frames ago.
    if (!slot.submit.empty())
    {
        gfx::g_RHI->wait(slot.submit);
        slot.submit = {};
    }

    // Swap the slot's deferred list out under the lock, release it outside (destructors may defer more).
    std::vector<std::shared_ptr<void>> released;
    {
        std::lock_guard lock(m_deferred_cs);
        m_slot = slot_index;
        released.swap(slot.deferred);
    }
    released.clear();

    slot.constants_used = 0;
    slot.staging_used = 0;

    // Run uploads queued since the last frame.
    std::vector<std::function<void(UploadContext&)>> uploads;
    {
        std::lock_guard lock(m_upload_cs);
        uploads.swap(m_uploads);
    }
    if (!uploads.empty())
    {
        UploadContext context{ cmd, *m_images, *this };
        for (auto& work : uploads)
        {
            work(context);
        }
    }

    return slot_index;
}

void FrameResources::end_frame(gfx::SubmitHandle submit)
{
    Slot& slot = m_slots[m_slot];
    slot.submit = submit;

    // Make the CPU writes visible on non-coherent memory.
    if (slot.constants_used > 0)
    {
        gfx::g_RHI->flush_mapped_memory(m_constant_ring, m_slot * c_constant_ring_size, slot.constants_used);
    }
    if (slot.staging_used > 0)
    {
        gfx::g_RHI->flush_mapped_memory(m_staging_ring, m_slot * c_staging_ring_size, slot.staging_used);
    }

    ++m_frame_number;
}

ConstantAllocation FrameResources::allocate_constants(u64 size)
{
    Slot& slot = m_slots[m_slot];

    u64 const alignment = std::max<u64>(gfx::g_RHI->get_device_properties().min_uniform_buffer_offset_alignment, 16);
    u64 const aligned_size = align_up(std::max<u64>(size, 1), alignment);
    u64 const offset = align_up(slot.constants_used, alignment);

    if (offset + aligned_size > c_constant_ring_size)
    {
        LOG_ERROR(Graphics, "Constant ring exhausted ({} bytes requested, {} of {} used)", size, slot.constants_used, c_constant_ring_size);
#ifdef _DEBUG
        FAILMSG("Constant ring exhausted", 0);
#endif
        return {};
    }

    slot.constants_used = offset + aligned_size;

    u64 const ring_offset = m_slot * c_constant_ring_size + offset;
    ConstantAllocation allocation;
    allocation.buffer = m_constant_ring;
    allocation.offset = ring_offset;
    allocation.size = aligned_size;
    allocation.cpu = m_constant_cpu + ring_offset;
    return allocation;
}

void FrameResources::defer_release(gfx::ImageHandle image)
{
    if (!image)
    {
        return;
    }
    std::shared_ptr<void> holder = std::make_shared<DeferredImage>(std::move(image), m_images);
    std::lock_guard lock(m_deferred_cs);
    m_slots[m_slot].deferred.push_back(std::move(holder));
}

void FrameResources::defer_release(gfx::BufferHandle buffer)
{
    if (!buffer)
    {
        return;
    }
    std::lock_guard lock(m_deferred_cs);
    m_slots[m_slot].deferred.push_back(std::move(buffer));
}

void FrameResources::defer_release(gfx::PipelineHandle pipeline)
{
    if (!pipeline)
    {
        return;
    }
    std::shared_ptr<void> holder = std::make_shared<DeferredPipeline>(std::move(pipeline));
    std::lock_guard lock(m_deferred_cs);
    m_slots[m_slot].deferred.push_back(std::move(holder));
}

void FrameResources::enqueue_upload(std::function<void(UploadContext&)> work)
{
    std::lock_guard lock(m_upload_cs);
    m_uploads.push_back(std::move(work));
}

UploadContext::Staging UploadContext::allocate_staging(u64 size, u64 alignment)
{
    FrameResources::Slot& slot = frame.m_slots[frame.m_slot];

    alignment = std::max<u64>(alignment, 1);
    u64 const offset = align_up(slot.staging_used, alignment);

    if (offset + size <= FrameResources::c_staging_ring_size)
    {
        slot.staging_used = offset + size;
        u64 const ring_offset = frame.m_slot * FrameResources::c_staging_ring_size + offset;
        return Staging{ frame.m_staging_ring, ring_offset, frame.m_staging_cpu + ring_offset };
    }

    // Doesn't fit the ring: dedicated buffer, kept alive until the frame slot is released.
    gfx::BufferHandle buffer = gfx::g_RHI->create_buffer(gfx::BufferDesc{
        .debug_name = "StagingDedicated",
        .size = std::max<u64>(size, 1),
        .usage_flags = gfx::BufferUsageBits::TransferSrc,
        .allocation_flags = gfx::BufferAllocationBits::HostAccessSequentialWrite | gfx::BufferAllocationBits::CreateMapped,
    });
    Staging staging;
    staging.buffer = buffer;
    staging.offset = 0;
    staging.cpu = gfx::g_RHI->get_mapped_ptr(buffer);
    frame.defer_release(std::move(buffer));
    return staging;
}

void UploadContext::upload_image(gfx::ImageHandle const& image, u32 mip, u32 layer, void const* data, u64 size)
{
    Staging staging = allocate_staging(size, 16);
    std::memcpy(staging.cpu, data, size);
    if (staging.buffer != frame.m_staging_ring)
    {
        gfx::g_RHI->flush_mapped_memory(staging.buffer, 0, size);
    }

    images.require(cmd, image, gfx::ImageLayout::TransferDstOptimal);
    cmd.copy_buffer_to_image(staging.buffer, staging.offset, image, mip, layer);
    images.require(cmd, image, gfx::ImageLayout::ShaderReadOnlyOptimal);
}

void UploadContext::upload_buffer(gfx::BufferHandle const& buffer, u64 offset, void const* data, u64 size)
{
    Staging staging = allocate_staging(size, 16);
    std::memcpy(staging.cpu, data, size);
    if (staging.buffer != frame.m_staging_ring)
    {
        gfx::g_RHI->flush_mapped_memory(staging.buffer, 0, size);
    }

    cmd.copy_buffer(staging.buffer, staging.offset, buffer, offset, size);

    cmd.buffer_barrier(
        buffer,
        gfx::PipelineStageBits::AllTransfer,
        gfx::AccessBits::TransferWrite,
        gfx::PipelineStageBits::DrawIndirect | gfx::PipelineStageBits::VertexInput | gfx::PipelineStageBits::VertexShader | gfx::PipelineStageBits::FragmentShader | gfx::PipelineStageBits::ComputeShader,
        gfx::AccessBits::IndirectCommandRead | gfx::AccessBits::IndexRead | gfx::AccessBits::VertexAttributeRead | gfx::AccessBits::UniformRead | gfx::AccessBits::ShaderRead);
}

} // namespace Graphics
