#include "rhi.pch.h"
#include "vk_rhi.h"

#include <SDL.h>
#include <SDL_vulkan.h>

#include "gfx/rhi.h"
#include "gfx/gfx_types.h"
#include "gfx/shader_cache.h"
#include "gfx/pipeline_registry.h"
#include "rhi_core/core_helpers.h"

#include "vk_rhi_types.h"
#include "vk_rhi_internal.h"
#include "vk_swapchain.h"
#include "vk_command_buffer.h"

namespace gfx
{

ImageHandle VulkanRHI::create_image(ImageDesc const& create_info)
{
    return create_resource<VulkanImageRHI>(create_info);
}

void VulkanRHI::destroy(ImageHandle const& image)
{
    cast_to<VulkanImageRHI>(image)->destroy();
}

BufferHandle VulkanRHI::create_buffer(BufferDesc const& create_info)
{
    auto buffer = std::make_shared<VulkanBufferRHI>();

    buffer->m_usage_flags = rhi_flag_convert<vk::BufferUsageFlags>(create_info.usage_flags);
    assert(buffer->m_usage_flags);

    buffer->m_alloc_flags = rhi_flag_convert<VmaAllocationCreateFlags>(create_info.allocation_flags);
    //assert(buffer->m_alloc_flags != 0);

    vk::BufferCreateInfo buffer_ci{
        .size = create_info.size,
        .usage = buffer->m_usage_flags
    };

    // HostAccessRandom marks a CPU-read (GPU -> CPU readback) buffer: prefer cached host memory for it.
    const bool is_readback = bool(create_info.allocation_flags & BufferAllocationBits::HostAccessRandom);
    VmaAllocationCreateInfo buffer_alloc_ci{
        .flags = buffer->m_alloc_flags,
        .usage = is_readback ? VMA_MEMORY_USAGE_AUTO_PREFER_HOST : VMA_MEMORY_USAGE_AUTO // #TODO: analyse the various options here and see if this needs exposing or not
    };

    {
        VkBuffer vk_buffer;
        VmaAllocation allocation;
        chk(vmaCreateBufferWithAlignment(m_allocator, &(*buffer_ci), &buffer_alloc_ci, 16, &vk_buffer, &allocation, nullptr));
        buffer->m_buffer = vk::Buffer(vk_buffer);
        buffer->m_allocation = allocation;
    }

    if (create_info.debug_name.size() > 0)
    {
        set_debug_name(buffer->m_buffer, create_info.debug_name.data());
    }

    if (create_info.allocation_flags & BufferAllocationBits::CreateMapped)
    {
        vmaMapMemory(m_allocator, buffer->m_allocation, &buffer->m_mapped_ptr);
    }

    buffer->m_size = create_info.size;

    buffer->m_descriptor = vk::DescriptorBufferInfo{
        .buffer = buffer->m_buffer,
        .offset = 0,
        .range = buffer->m_size
    };

    return buffer;
}

void VulkanRHI::destroy(BufferHandle const& buffer)
{
    cast_to<VulkanBufferRHI>(buffer)->release();
}

void VulkanBufferRHI::release()
{
    if (!m_buffer)
        return;

    // The RHI owns the allocator; if it is already gone the allocation went down with it.
    if (!g_RHI)
        return;
    auto allocator = static_cast<VulkanRHI*>(g_RHI.get())->get_allocator();

    if (m_mapped_ptr)
    {
        vmaUnmapMemory(allocator, m_allocation);
        m_mapped_ptr = nullptr;
    }

    vmaDestroyBuffer(allocator, m_buffer, m_allocation);
    m_buffer = nullptr;
    m_allocation = nullptr;
}

TimestampPoolHandle VulkanRHI::create_timestamp_pool(uint32_t count)
{
    return create_resource<VulkanTimestampPoolRHI>(count);
}

bool VulkanRHI::get_timestamp_results(TimestampPoolHandle const& pool, uint32_t first, uint32_t count, std::span<uint64_t> results)
{
    assert(results.size() >= count);
    auto vk_pool = cast_to<VulkanTimestampPoolRHI>(pool);

    // Without eWait this returns eNotReady, and fills nothing we trust, while any query is unavailable.
    std::vector<uint64_t> raw(count);
    vk::Result const result = m_device.getQueryPoolResults(vk_pool->get(), first, count, count * sizeof(uint64_t), raw.data(), sizeof(uint64_t), vk::QueryResultFlagBits::e64);
    if (result != vk::Result::eSuccess)
        return false;

    std::copy(raw.begin(), raw.end(), results.begin());
    return true;
}

double VulkanRHI::get_timestamp_period_ns() const
{
    return m_physical_device.getProperties().limits.timestampPeriod;
}

void VulkanTimestampPoolRHI::create(uint32_t count)
{
    m_count = count;
    m_pool = chk(VulkanRHI::get()->get_device().createQueryPool(vk::QueryPoolCreateInfo{
        .queryType = vk::QueryType::eTimestamp,
        .queryCount = count
    }));
}

VulkanTimestampPoolRHI::~VulkanTimestampPoolRHI()
{
    // If the RHI is already gone the device (and the pool) went with it.
    if (m_pool && g_RHI)
        static_cast<VulkanRHI*>(g_RHI.get())->get_device().destroyQueryPool(m_pool);
}

SamplerHandle VulkanRHI::create_sampler(SamplerDesc const& create_info)
{
    return create_resource<VulkanSamplerRHI>(create_info);
}

void VulkanRHI::destroy(SamplerHandle const& sampler)
{
    cast_to<VulkanSamplerRHI>(sampler)->destroy();
}

void* VulkanRHI::get_mapped_ptr(BufferHandle const& buffer)
{
    return cast_to<VulkanBufferRHI>(buffer)->get_mapped_ptr();
}

void* VulkanRHI::map(BufferHandle const& buffer)
{
    auto buf = cast_to<VulkanBufferRHI>(buffer);
    assert(!buf->m_mapped_ptr && "Buffer is already mapped (created with CreateMapped, or map called twice).");
    chk(vmaMapMemory(m_allocator, buf->m_allocation, &buf->m_mapped_ptr));
    return buf->m_mapped_ptr;
}

void VulkanRHI::unmap(BufferHandle const& buffer)
{
    auto buf = cast_to<VulkanBufferRHI>(buffer);
    assert(buf->m_mapped_ptr && "Buffer is not mapped.");
    // VMA maps whole memory blocks and reference counts them: the block is only unmapped once nothing else in
    // it is mapped.
    vmaUnmapMemory(m_allocator, buf->m_allocation);
    buf->m_mapped_ptr = nullptr;
}

void VulkanRHI::flush_mapped_memory(BufferHandle const& buffer, size_t offset, size_t size)
{
    vmaFlushAllocation(m_allocator, cast_to<VulkanBufferRHI>(buffer)->m_allocation, offset, size);
}

void VulkanRHI::invalidate_mapped_memory(BufferHandle const& buffer, size_t offset, size_t size)
{
    vmaInvalidateAllocation(m_allocator, cast_to<VulkanBufferRHI>(buffer)->m_allocation, offset, size);
}

void VulkanRHI::upload(BufferHandle const& buffer, uint64_t offset, uint64_t size, const void* data)
{
    // #TODO
    assert(false && "implement me");
}

void VulkanRHI::upload(ImageHandle const& image, ImageSubresourceRange const& range, const void* data, uint64_t size)
{
    assert(data && size > 0);

    auto vk_image = cast_to<VulkanImageRHI>(image);
    // Host-coherent staging buffer, so the memcpy is visible to the GPU without a flush.
    auto staging = std::make_shared<VulkanBufferRHI>();
    {
        vk::BufferCreateInfo buffer_ci{
            .size = size,
            .usage = vk::BufferUsageFlagBits::eTransferSrc
        };
        VmaAllocationCreateInfo alloc_ci{
            .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
            .usage = VMA_MEMORY_USAGE_AUTO,
            .requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        };

        VkBuffer vk_buffer;
        chk(vmaCreateBuffer(m_allocator, &(*buffer_ci), &alloc_ci, &vk_buffer, &staging->m_allocation, nullptr));
        staging->m_buffer = vk::Buffer(vk_buffer);
        staging->m_size = size;
        set_debug_name(staging->m_buffer, "Image upload staging buffer");

        chk(vmaMapMemory(m_allocator, staging->m_allocation, &staging->m_mapped_ptr));
    }
    std::memcpy(staging->m_mapped_ptr, data, size);

    // A copy targets a single mip level.
    ImageSubresourceRange mip_range{
        .aspect_mask = range.aspect_mask,
        .base_mip_level = range.base_mip_level,
        .level_count = 1,
        .base_array_layer = range.base_array_layer,
        .layer_count = range.layer_count
    };

    // Nothing to wait for (old contents are discarded); the copy waits for the layout change.
    ImageMemoryBarrierDesc to_transfer_dst{
        .src_stages = PipelineStageBits::None,
        .src_access = AccessBits::None,
        .dst_stages = PipelineStageBits::AllTransfer,
        .dst_access = AccessBits::TransferWrite,
        .old_layout = ImageLayout::Undefined,
        .new_layout = ImageLayout::TransferDstOptimal,
        .subresource_range = mip_range,
        .image = image,
    };

    // Make the copy's writes visible to fragment shader reads in later submits on this queue.
    ImageMemoryBarrierDesc to_shader_read{
        .src_stages = PipelineStageBits::AllTransfer,
        .src_access = AccessBits::TransferWrite,
        .dst_stages = PipelineStageBits::FragmentShader | PipelineStageBits::ComputeShader,
        .dst_access = AccessBits::ShaderRead,
        .old_layout = ImageLayout::TransferDstOptimal,
        .new_layout = ImageLayout::ReadOnlyOptimal,
        .subresource_range = mip_range,
        .image = image,
    };

    // Each mip level halves the size, down to a minimum of 1.
    uint32_t mip = mip_range.base_mip_level;
    ImageRangeDesc image_range{
        .buffer_offset = 0,
        .buffer_row_length = 0,
        .buffer_image_height = 0,
        .subresource_range = mip_range,
        .image_offset = { 0, 0, 0 },
        .image_extent = {
            std::max(1u, vk_image->get_width() >> mip),
            std::max(1u, vk_image->get_height() >> mip),
            std::max(1u, vk_image->get_depth() >> mip)
        }
    };
    CommandBufferHandle cb = acquire_command_buffer();
    cb->push_debug_label("Image upload");
    cb->pipeline_barrier({}, {}, to_transfer_dst);
    cb->copy_to_image(staging, image, ImageLayout::TransferDstOptimal, image_range);
    cb->pipeline_barrier({}, {}, to_shader_read);
    cb->pop_debug_label();

    // Block on the submit's fence; after that the staging buffer is no longer in use.
    wait(submit(cb));
    destroy(staging);
}

uint64_t VulkanRHI::get_gpu_address(BufferHandle const& buffer) const
{
    vk::BufferDeviceAddressInfo buffer_address_info{
        .buffer = cast_to<VulkanBufferRHI>(buffer)->m_buffer
    };
    return m_device.getBufferAddress(buffer_address_info);
}

void VulkanImageRHI::create(ImageDesc const& create_info)
{
    auto rhi = VulkanRHI::get();
    auto allocator = rhi->get_allocator();
    auto device = rhi->get_device();

    auto format = rhi_flag_convert<vk::Format>(create_info.format);

    const bool is_cube = create_info.type == ImageType::Cube;
    const uint32_t layer_count = is_cube ? 6 : std::max(create_info.array_layers, 1u);
    const bool is_array = !is_cube && layer_count > 1;

    vk::ImageCreateInfo image_ci{
        .flags = is_cube ? vk::ImageCreateFlagBits::eCubeCompatible : vk::ImageCreateFlags{},
        .imageType = vk::ImageType::e2D,
        .format = format,
        .extent = {.width = create_info.width, .height = create_info.height, .depth = create_info.depth},
        .mipLevels = create_info.mip_levels,
        .arrayLayers = layer_count,
        .samples = static_cast<vk::SampleCountFlagBits>(std::max(create_info.sample_count, 1u)),
        .tiling = vk::ImageTiling::eOptimal,
        .usage = rhi_flag_convert<vk::ImageUsageFlags>(create_info.usage),
        .initialLayout = rhi_flag_convert<vk::ImageLayout>(create_info.initial_layout)
    };
    m_create_info = create_info;

    VmaAllocationCreateInfo alloc_ci{
        .flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO
    };
    VkImage image;
    chk(vmaCreateImage(allocator, reinterpret_cast<VkImageCreateInfo const*>(&image_ci), &alloc_ci, &image, &m_allocation, nullptr));
    m_image = image;

    // #TODO: pass in as param
    constexpr bool create_view = true;
    if (create_view)
    {
        bool is_depth_format = format >= vk::Format::eD16Unorm && format <= vk::Format::eD32SfloatS8Uint;
        vk::ImageViewCreateInfo image_view_ci{
            .image = m_image,
            .viewType = is_cube ? vk::ImageViewType::eCube : (is_array ? vk::ImageViewType::e2DArray : vk::ImageViewType::e2D),
            .format = format,
            .subresourceRange = {.aspectMask = !is_depth_format ? vk::ImageAspectFlagBits::eColor : vk::ImageAspectFlagBits::eDepth, .levelCount = create_info.mip_levels, .layerCount = layer_count}
        };
        m_view = *device.createImageView(image_view_ci);
        m_view_ci = image_view_ci;

        // Shaders can't write through a cube view, so cube images also get a 2D-array view of the 6 faces.
        if (is_cube)
        {
            image_view_ci.viewType = vk::ImageViewType::e2DArray;
            m_array_view = *device.createImageView(image_view_ci);
            m_array_view_ci = image_view_ci;
        }
    }
}

vk::ImageView VulkanImageRHI::get_subresource_view(uint32_t base_mip, uint32_t mip_count, uint32_t base_layer, uint32_t layer_count, bool force_array)
{
    if (m_is_swapchain_image)
        return m_view;

    std::scoped_lock lock(m_subresource_view_mutex);
    std::array<uint32_t, 5> const key{ base_mip, mip_count, base_layer, layer_count, force_array ? 1u : 0u };
    if (auto it = m_subresource_views.find(key); it != m_subresource_views.end())
        return it->second;

    assert(base_mip + mip_count <= m_create_info.mip_levels);
    assert(base_layer + layer_count <= get_array_layers());

    vk::ImageViewCreateInfo view_ci = m_view_ci;
    view_ci.viewType = (layer_count > 1 || force_array) ? vk::ImageViewType::e2DArray : vk::ImageViewType::e2D;
    view_ci.subresourceRange.baseMipLevel = base_mip;
    view_ci.subresourceRange.levelCount = mip_count;
    view_ci.subresourceRange.baseArrayLayer = base_layer;
    view_ci.subresourceRange.layerCount = layer_count;

    vk::ImageView view = *VulkanRHI::get()->get_device().createImageView(view_ci);
    m_subresource_views.emplace(key, view);
    return view;
}

vk::ImageViewCreateInfo const& VulkanImageRHI::get_view_create_info(BindGroupType type) const
{
    assert(!m_is_swapchain_image && "Swapchain images have no stored view create info.");
    if (type == BindGroupType::StorageImage && m_array_view)
        return m_array_view_ci;
    return m_view_ci;
}

vk::DescriptorImageInfo VulkanImageRHI::get_descriptor_info(BindGroupType type) const
{
    if (type == BindGroupType::StorageImage)
    {
        return vk::DescriptorImageInfo{
            .imageView = get_storage_view(),
            .imageLayout = vk::ImageLayout::eGeneral
        };
    }

    if (type == BindGroupType::SampledImage)
    {
        return vk::DescriptorImageInfo{
            .imageView = m_view,
            .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal
        };
    }

    return vk::DescriptorImageInfo{
        .sampler = VulkanRHI::get()->get_linear_sampler(),
        .imageView = m_view,
        .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal
    };
}

void VulkanImageRHI::destroy()
{
    if (m_is_swapchain_image)
        return;

    if (m_image)
    {
        auto rhi = VulkanRHI::get();
        auto allocator = rhi->get_allocator();
        auto device = rhi->get_device();
        {
            std::scoped_lock lock(m_subresource_view_mutex);
            for (auto& [key, view] : m_subresource_views)
                device.destroyImageView(view);
            m_subresource_views.clear();
        }
        device.destroyImageView(m_view);
        if (m_array_view)
            device.destroyImageView(m_array_view);
        vmaDestroyImage(allocator, m_image, m_allocation);

        m_image = nullptr;
        m_view = nullptr;
        m_array_view = nullptr;
        m_allocation = nullptr;
    }
}

void VulkanSamplerRHI::create(SamplerDesc const& create_info)
{
    auto rhi = VulkanRHI::get();

    // Anisotropy needs the feature and must stay within the device limit.
    float const max_anisotropy = std::min(create_info.max_anisotropy, rhi->get_device_properties().max_sampler_anisotropy);
    bool const anisotropy_enable = rhi->get_device_features().sampler_anisotropy && max_anisotropy > 1.0f;

    m_create_info = vk::SamplerCreateInfo{
        .magFilter = rhi_flag_convert<vk::Filter>(create_info.mag_filter),
        .minFilter = rhi_flag_convert<vk::Filter>(create_info.min_filter),
        .mipmapMode = rhi_flag_convert<vk::SamplerMipmapMode>(create_info.mipmap_mode),
        .addressModeU = rhi_flag_convert<vk::SamplerAddressMode>(create_info.address_u),
        .addressModeV = rhi_flag_convert<vk::SamplerAddressMode>(create_info.address_v),
        .addressModeW = rhi_flag_convert<vk::SamplerAddressMode>(create_info.address_w),
        .mipLodBias = create_info.mip_lod_bias,
        .anisotropyEnable = anisotropy_enable,
        .maxAnisotropy = anisotropy_enable ? max_anisotropy : 1.0f,
        .compareEnable = create_info.compare_enable,
        .compareOp = rhi_flag_convert<vk::CompareOp>(create_info.compare_op),
        .minLod = create_info.min_lod,
        .maxLod = create_info.max_lod,
        .borderColor = rhi_flag_convert<vk::BorderColor>(create_info.border_color),
    };

    m_sampler = chk(rhi->get_device().createSampler(m_create_info));

    if (!create_info.debug_name.empty())
    {
        rhi->set_debug_name(m_sampler, create_info.debug_name);
    }
}

void VulkanSamplerRHI::destroy()
{
    if (m_sampler)
    {
        VulkanRHI::get()->get_device().destroySampler(m_sampler);
        m_sampler = nullptr;
    }
}

vk::Sampler VulkanRHI::get_linear_sampler() const
{
    if (!m_global_linear_sampler)
    {
        m_global_linear_sampler = chk(m_device.createSampler({
            .magFilter = vk::Filter::eLinear,
            .minFilter = vk::Filter::eLinear,
            .mipmapMode = vk::SamplerMipmapMode::eLinear,
            .addressModeU = vk::SamplerAddressMode::eRepeat,
            .addressModeV = vk::SamplerAddressMode::eRepeat,
            .addressModeW = vk::SamplerAddressMode::eRepeat,
            .maxLod = 1.0f
        }));
        set_debug_name<vk::Sampler>(m_global_linear_sampler, "Linear Sampler");
    }
    return m_global_linear_sampler;
}

} // namespace gfx
