#include "graphics.pch.h"
#include "DescriptorBindings.h"
#include "core/Logging.h"

#include <bit>

namespace Graphics
{

namespace
{

// Slots per register class (b0..b3, t0..t15, u0..u3, s0..s3), matching BindingOffset.
constexpr u32 c_num_constant_buffers = BindingOffset::ShaderResource - BindingOffset::ConstantBuffer;
constexpr u32 c_num_shader_resources = BindingOffset::UnorderedAccess - BindingOffset::ShaderResource;
constexpr u32 c_num_unordered_access = BindingOffset::Sampler - BindingOffset::UnorderedAccess;
constexpr u32 c_num_samplers = BindingOffset::Count - BindingOffset::Sampler;

constexpr u64 c_default_buffer_size = 64 * 1024;

} // namespace

void DescriptorBindings::cb(u32 slot, ConstantAllocation const& alloc)
{
    ASSERT(slot < c_num_constant_buffers);
    u32 const binding = BindingOffset::ConstantBuffer + slot;
    if (slot >= c_num_constant_buffers)
    {
        return;
    }

    if (!alloc.buffer)
    {
        m_writes[binding] = {};
        m_set_mask &= ~(1u << binding);
        return;
    }

    m_writes[binding] = alloc.as_descriptor(binding);
    m_set_mask |= 1u << binding;
}

void DescriptorBindings::srv(u32 slot, gfx::ImageHandle const& image)
{
    ASSERT(slot < c_num_shader_resources);
    u32 const binding = BindingOffset::ShaderResource + slot;
    if (slot >= c_num_shader_resources)
    {
        return;
    }

    if (!image)
    {
        m_writes[binding] = {};
        m_set_mask &= ~(1u << binding);
        return;
    }

    gfx::PushDescriptorWrite write;
    write.binding = binding;
    write.type = gfx::BindGroupType::SampledImage;
    write.image = image;
    write.layout = gfx::ImageLayout::ShaderReadOnlyOptimal;
    m_writes[binding] = std::move(write);
    m_set_mask |= 1u << binding;
}

void DescriptorBindings::srv(u32 slot, gfx::BufferHandle const& buffer, u64 offset, u64 range)
{
    ASSERT(slot < c_num_shader_resources);
    u32 const binding = BindingOffset::ShaderResource + slot;
    if (slot >= c_num_shader_resources)
    {
        return;
    }

    if (!buffer)
    {
        m_writes[binding] = {};
        m_set_mask &= ~(1u << binding);
        return;
    }

    gfx::PushDescriptorWrite write;
    write.binding = binding;
    write.type = gfx::BindGroupType::StorageBuffer;
    write.buffer = buffer;
    write.buffer_offset = offset;
    write.buffer_range = range;
    m_writes[binding] = std::move(write);
    m_set_mask |= 1u << binding;
}

void DescriptorBindings::uav(u32 slot, gfx::ImageHandle const& image)
{
    ASSERT(slot < c_num_unordered_access);
    u32 const binding = BindingOffset::UnorderedAccess + slot;
    if (slot >= c_num_unordered_access)
    {
        return;
    }

    if (!image)
    {
        m_writes[binding] = {};
        m_set_mask &= ~(1u << binding);
        return;
    }

    gfx::PushDescriptorWrite write;
    write.binding = binding;
    write.type = gfx::BindGroupType::StorageImage;
    write.image = image;
    write.layout = gfx::ImageLayout::General;
    m_writes[binding] = std::move(write);
    m_set_mask |= 1u << binding;
}

void DescriptorBindings::uav(u32 slot, gfx::BufferHandle const& buffer, u64 offset, u64 range)
{
    ASSERT(slot < c_num_unordered_access);
    u32 const binding = BindingOffset::UnorderedAccess + slot;
    if (slot >= c_num_unordered_access)
    {
        return;
    }

    if (!buffer)
    {
        m_writes[binding] = {};
        m_set_mask &= ~(1u << binding);
        return;
    }

    gfx::PushDescriptorWrite write;
    write.binding = binding;
    write.type = gfx::BindGroupType::StorageBuffer;
    write.buffer = buffer;
    write.buffer_offset = offset;
    write.buffer_range = range;
    m_writes[binding] = std::move(write);
    m_set_mask |= 1u << binding;
}

void DescriptorBindings::sampler(u32 slot, gfx::SamplerHandle const& sampler)
{
    ASSERT(slot < c_num_samplers);
    u32 const binding = BindingOffset::Sampler + slot;
    if (slot >= c_num_samplers)
    {
        return;
    }

    if (!sampler)
    {
        m_writes[binding] = {};
        m_set_mask &= ~(1u << binding);
        return;
    }

    gfx::PushDescriptorWrite write;
    write.binding = binding;
    write.type = gfx::BindGroupType::Sampler;
    write.sampler = sampler;
    m_writes[binding] = std::move(write);
    m_set_mask |= 1u << binding;
}

void DescriptorBindings::clear()
{
    m_writes = {};
    m_set_mask = 0;
}

void DescriptorBindings::init()
{
    ASSERT(!m_default_image);

    // RHI::upload blocks and records its own command buffer, so this must run outside a frame (GpuDevice::init).
    m_default_image = gfx::g_RHI->create_image(gfx::ImageDesc{
        .debug_name = "DefaultBindingImage",
        .width = 1,
        .height = 1,
        .format = gfx::ColorFormat::R8G8B8A8Unorm,
        .usage = gfx::ImageUsageFlagBits::Sampled | gfx::ImageUsageFlagBits::TransferDst,
    });
    u32 const black = 0xFF000000u; // opaque black
    gfx::ImageSubresourceRange range;
    range.aspect_mask = gfx::ImageAspectBits::Color;
    gfx::g_RHI->upload(m_default_image, range, &black, sizeof(black));

    m_default_buffer = gfx::g_RHI->create_buffer(gfx::BufferDesc{
        .debug_name = "DefaultBindingBuffer",
        .size = c_default_buffer_size,
        .usage_flags = gfx::BufferUsageBits::UniformBuffer | gfx::BufferUsageBits::StorageBuffer,
        .allocation_flags = gfx::BufferAllocationBits::HostAccessSequentialWrite | gfx::BufferAllocationBits::CreateMapped,
    });
    if (void* ptr = gfx::g_RHI->get_mapped_ptr(m_default_buffer))
    {
        std::memset(ptr, 0, c_default_buffer_size);
        gfx::g_RHI->flush_mapped_memory(m_default_buffer, 0, c_default_buffer_size);
    }

    m_default_sampler = gfx::g_RHI->create_sampler(gfx::SamplerDesc{ .debug_name = "DefaultBindingSampler" });
}

void DescriptorBindings::deinit()
{
    clear();
    m_reported.clear();
    if (m_default_image)
    {
        gfx::g_RHI->destroy(m_default_image);
        m_default_image.reset();
    }
    if (m_default_buffer)
    {
        gfx::g_RHI->destroy(m_default_buffer);
        m_default_buffer.reset();
    }
    if (m_default_sampler)
    {
        gfx::g_RHI->destroy(m_default_sampler);
        m_default_sampler.reset();
    }
}

void DescriptorBindings::report_missing(gfx::IRHIPipeline const* pipeline, u64 missing_mask)
{
    if (!m_reported.insert(pipeline).second)
    {
        return;
    }
    LOG_WARNING(Graphics, "Pipeline uses bindings nobody set (binding mask {:#x}); binding defaults instead", missing_mask);
}

void DescriptorBindings::flush(gfx::ICommandBuffer& cmd, gfx::PipelineHandle const& pipeline)
{
    if (!pipeline || !pipeline->is_valid())
    {
        return; // the command buffer skips draws with an invalid pipeline anyway
    }

    constexpr u64 c_all_bindings = (u64{ 1 } << BindingOffset::Count) - 1;
    u64 const used_mask = pipeline->get_push_descriptor_binding_mask() & c_all_bindings;
    u64 const missing_mask = used_mask & ~u64{ m_set_mask };

    if (missing_mask != 0)
    {
        report_missing(pipeline.get(), missing_mask);
    }

    std::array<gfx::PushDescriptorWrite, BindingOffset::Count> writes;
    u32 count = 0;

    u64 remaining = used_mask;
    while (remaining != 0)
    {
        u32 const binding = static_cast<u32>(std::countr_zero(remaining));
        remaining &= remaining - 1;

        if (m_set_mask & (1u << binding))
        {
            writes[count++] = m_writes[binding];
            continue;
        }

        // Bound in place of a missing binding, by register class.
        gfx::PushDescriptorWrite write;
        write.binding = binding;
        if (binding < BindingOffset::ShaderResource)
        {
            write.type = gfx::BindGroupType::UniformBuffer;
            write.buffer = m_default_buffer;
            write.buffer_range = c_default_buffer_size;
        }
        else if (binding < BindingOffset::UnorderedAccess)
        {
            write.type = gfx::BindGroupType::SampledImage;
            write.image = m_default_image;
            write.layout = gfx::ImageLayout::ShaderReadOnlyOptimal;
        }
        else if (binding < BindingOffset::Sampler)
        {
            continue; // no sensible default for storage resources; the log above names the pipeline
        }
        else
        {
            write.type = gfx::BindGroupType::Sampler;
            write.sampler = m_default_sampler;
        }
        writes[count++] = std::move(write);
    }

    if (count > 0)
    {
        cmd.push_descriptors(pipeline, gfx::ArrayProxy<gfx::PushDescriptorWrite>(writes.data(), count));
    }
}

} // namespace Graphics
