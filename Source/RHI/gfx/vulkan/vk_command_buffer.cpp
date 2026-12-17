#include "rhi.pch.h"
#include "vk_command_buffer.h"
#include "vk_rhi.h"
#include "vk_swapchain.h"

#include "rhi_core/core_assert.h"

namespace gfx
{

void VulkanCommandBuffer::set_push_constant(PipelineHandle const& pipeline, ShaderStageFlags shader_stages, uint32_t offset, uint32_t size, const void* data)
{
	vk::CommandBuffer cb = get_vk_buffer();

	auto layout = std::static_pointer_cast<VulkanPipelineRHI>(pipeline)->get_layout();
	if (layout)
	{
		// Legacy, still needed?
        cb.pushConstants(layout, rhi_flag_convert<vk::ShaderStageFlags>(shader_stages), offset, size, data);
	}
	else
	{
        cb.pushDataEXT({
            .offset = offset,
			.data = { data, size }
        });
	}
}

void VulkanCommandBuffer::bind(PipelineHandle const& pipeline, BindGroupHandle const& bind_group)
{
	vk::CommandBuffer cb = get_vk_buffer();

	// The build failure was already logged when the pipeline was created or reloaded.
	m_pipeline_bound = pipeline && pipeline->is_valid();
	if (!m_pipeline_bound)
		return;

	auto vk_bindgroup = std::static_pointer_cast<VulkanBindGroupRHI>(bind_group);
	auto vk_pipeline = std::static_pointer_cast<VulkanPipelineRHI>(pipeline);

	// NOTE: storing this at top level here so it stays in scope until the descriptor update function is called. 

	if (vk_bindgroup)
	{
        vk::DescriptorSet descriptor_set = vk_bindgroup->get();
        cb.bindDescriptorSets(vk_pipeline->get_bind_point(), vk_pipeline->get_layout(), 0, { descriptor_set }, {});
	}
	cb.bindPipeline(vk_pipeline->get_bind_point(), vk_pipeline->get_pipeline());
}

void VulkanCommandBuffer::push_descriptors(PipelineHandle const& pipeline, ArrayProxy<PushDescriptorWrite> writes)
{
	if (!pipeline || !pipeline->is_valid() || writes.size() == 0)
		return;

	auto vk_pipeline = std::static_pointer_cast<VulkanPipelineRHI>(pipeline);

	// The writes point into these, so reserve up front: a reallocation would leave dangling pointers.
	std::vector<vk::DescriptorBufferInfo> buffer_infos;
	std::vector<vk::DescriptorImageInfo> image_infos;
	buffer_infos.reserve(writes.size());
	image_infos.reserve(writes.size());
	std::vector<vk::WriteDescriptorSet> vk_writes;
	vk_writes.reserve(writes.size());

	for (PushDescriptorWrite const& write : writes)
	{
		vk::WriteDescriptorSet vk_write{
			.dstBinding = write.binding,
			.dstArrayElement = write.array_element,
			.descriptorCount = 1,
			.descriptorType = rhi_flag_convert<vk::DescriptorType>(write.type),
		};

		switch (write.type)
		{
		case BindGroupType::UniformBuffer:
		case BindGroupType::StorageBuffer:
		{
			assert(write.buffer);
			vk::DescriptorBufferInfo info = cast_to<VulkanBufferRHI>(write.buffer)->get_descriptor_info();
			info.offset = write.buffer_offset;
			info.range = write.buffer_range ? write.buffer_range : info.range - write.buffer_offset;
			buffer_infos.push_back(info);
			vk_write.pBufferInfo = &buffer_infos.back();
			break;
		}
		case BindGroupType::SampledImage:
		case BindGroupType::StorageImage:
		case BindGroupType::CombinedImageSampler:
		{
			assert(write.image);
			auto const* image = cast_to<VulkanImageRHI>(write.image);
			vk::DescriptorImageInfo info{
				.sampler = write.sampler ? cast_to<VulkanSamplerRHI>(write.sampler)->get() : vk::Sampler{},
				.imageView = write.type == BindGroupType::StorageImage ? image->get_storage_view() : image->get_view(),
				.imageLayout = rhi_flag_convert<vk::ImageLayout>(write.layout),
			};
			image_infos.push_back(info);
			vk_write.pImageInfo = &image_infos.back();
			break;
		}
		case BindGroupType::Sampler:
		{
			assert(write.sampler);
			image_infos.push_back(vk::DescriptorImageInfo{ .sampler = cast_to<VulkanSamplerRHI>(write.sampler)->get() });
			vk_write.pImageInfo = &image_infos.back();
			break;
		}
		}
		vk_writes.push_back(vk_write);
	}

	get_vk_buffer().pushDescriptorSet(vk_pipeline->get_bind_point(), vk_pipeline->get_layout(), 0, vk_writes);
}

// Turns an RHI heap bind into the Vulkan struct: the heap is given by device address, not by buffer handle.
static vk::BindHeapInfoEXT to_vk_bind_heap_info(HeapBindInfo const& bind_info)
{
	assert(bind_info.heap);
	uint64_t const buffer_size = cast_to<VulkanBufferRHI>(bind_info.heap)->get_descriptor_info().range;
	assert(bind_info.offset < buffer_size);
	uint64_t const size = bind_info.size ? bind_info.size : buffer_size - bind_info.offset;

	return vk::BindHeapInfoEXT{
		.heapRange = {
			.address = VulkanRHI::get()->get_gpu_address(bind_info.heap) + bind_info.offset,
			.size = size,
		},
		.reservedRangeOffset = bind_info.reserved_range_offset,
		.reservedRangeSize = bind_info.reserved_range_size,
	};
}

void VulkanCommandBuffer::bind_resource_heap(HeapBindInfo const& bind_info)
{
	vk::BindHeapInfoEXT const info = to_vk_bind_heap_info(bind_info);
	get_vk_buffer().bindResourceHeapEXT(&info);
}

void VulkanCommandBuffer::bind_sampler_heap(HeapBindInfo const& bind_info)
{
	vk::BindHeapInfoEXT const info = to_vk_bind_heap_info(bind_info);
	get_vk_buffer().bindSamplerHeapEXT(&info);
}

void VulkanCommandBuffer::bind_index_buffer(BufferHandle buffer, uint64_t offset, IndexType index_type)
{
	vk::CommandBuffer cb = get_vk_buffer();
	auto vk_buffer = std::static_pointer_cast<VulkanBufferRHI>(buffer);
	cb.bindIndexBuffer(vk_buffer->get_buffer(), offset, index_type == IndexType::U32 ? vk::IndexType::eUint32 : vk::IndexType::eUint16);
}

void VulkanCommandBuffer::bind_vertex_buffers(uint32_t first_binding, ArrayProxy<BufferHandle> buffers, ArrayProxy<uint64_t> offsets)
{
	vk::CommandBuffer cb = get_vk_buffer();
	auto vk_buffers = buffers
		| std::ranges::views::transform([](BufferHandle const& buffer) { return std::static_pointer_cast<VulkanBufferRHI>(buffer)->get_buffer(); })
		| std::ranges::to<std::vector<vk::Buffer>>();

	cb.bindVertexBuffers(first_binding, vk_buffers, offsets);
}

void VulkanCommandBuffer::draw(uint64_t vertex_count, uint32_t instance_count, uint64_t first_vertex, uint64_t first_instance)
{
	if (!m_pipeline_bound)
		return;

	vk::CommandBuffer cb = get_vk_buffer();
	cb.draw(vertex_count, instance_count, first_vertex, first_instance);
}

void VulkanCommandBuffer::draw_indexed(uint64_t index_count, uint32_t instance_count, uint64_t first_index, uint64_t vertex_offset, uint64_t first_instance)
{
	if (!m_pipeline_bound)
		return;

	vk::CommandBuffer cb = get_vk_buffer();
	cb.drawIndexed(index_count, instance_count, first_index, vertex_offset, first_instance);
}

void VulkanCommandBuffer::dispatch(uint32_t count_x, uint32_t count_y, uint32_t count_z)
{
	if (!m_pipeline_bound)
		return;

	vk::CommandBuffer cb = get_vk_buffer();
	cb.dispatch(count_x, count_y, count_z);
}

void VulkanCommandBuffer::draw_indirect(BufferHandle const& draw_arg_buffer, uint32_t offset /*= 0*/, uint32_t count /*= 1*/, uint32_t stride /*= 0*/)
{
	if (!m_pipeline_bound)
		return;

	vk::CommandBuffer cb = get_vk_buffer();
	auto vk_buffer = std::static_pointer_cast<VulkanBufferRHI>(draw_arg_buffer);
	cb.drawIndirect(vk_buffer->get_buffer(), offset, count, stride);
}

void VulkanCommandBuffer::update_buffer(BufferHandle const& buffer, uint64_t offset, uint64_t size, const void* data)
{
	vk::CommandBuffer cb = get_vk_buffer();
	auto vk_buffer = std::static_pointer_cast<VulkanBufferRHI>(buffer);
	cb.updateBuffer(vk_buffer->get_buffer(), offset, size, data);
}

void VulkanCommandBuffer::copy_buffer(BufferHandle const& src, uint64_t src_offset, BufferHandle const& dst, uint64_t dst_offset, uint64_t size)
{
	vk::CommandBuffer cb = get_vk_buffer();
	vk::BufferCopy region{
		.srcOffset = src_offset,
		.dstOffset = dst_offset,
		.size = size
	};
	cb.copyBuffer(cast_to<VulkanBufferRHI>(src)->get_buffer(), cast_to<VulkanBufferRHI>(dst)->get_buffer(), 1, &region);
}

void VulkanCommandBuffer::copy_to_image(BufferHandle const& buffer, ImageHandle const& image, ImageLayout image_layout, ArrayProxy<ImageRangeDesc> ranges)
{
    vk::CommandBuffer cb = get_vk_buffer();
    auto vk_buffer = std::static_pointer_cast<VulkanBufferRHI>(buffer);

    auto vk_image = std::static_pointer_cast<VulkanImageRHI>(image);

    std::vector<vk::BufferImageCopy> regions = ranges | std::ranges::views::transform([](ImageRangeDesc const& range) {
        return vk::BufferImageCopy{
            .bufferOffset = range.buffer_offset,
            .bufferRowLength = range.buffer_row_length,
            .bufferImageHeight = range.buffer_image_height,
            .imageSubresource = vk::ImageSubresourceLayers{
                .aspectMask = rhi_flag_convert<vk::ImageAspectFlags>(range.subresource_range.aspect_mask),
                .mipLevel = range.subresource_range.base_mip_level,
                .baseArrayLayer = range.subresource_range.base_array_layer,
                .layerCount = range.subresource_range.layer_count
            },
            .imageOffset = vk::Offset3D{ range.image_offset.x, range.image_offset.y, range.image_offset.z },
            .imageExtent = vk::Extent3D{ range.image_extent.width, range.image_extent.height, range.image_extent.depth }
        };
        }) | std::ranges::to<std::vector<vk::BufferImageCopy>>();

    cb.copyBufferToImage(vk_buffer->get_buffer(), vk_image->get_image(), rhi_flag_convert<vk::ImageLayout>(image_layout), regions);
}

namespace
{

vk::ImageAspectFlags aspect_for_format(ColorFormat format)
{
	switch (format)
	{
	case ColorFormat::D16Unorm:
	case ColorFormat::D32Sfloat:
	case ColorFormat::D16UnormS8Uint:
	case ColorFormat::D24UnormS8Uint:
	case ColorFormat::D32SfloatS8Uint:
		return vk::ImageAspectFlagBits::eDepth;
	default:
		return vk::ImageAspectFlagBits::eColor;
	}
}

uint32_t mip_extent(uint32_t size, uint32_t mip)
{
	return std::max(size >> mip, 1u);
}

// Stages and access that make a layout safe to move to (dst) or from (src, writes only).
struct LayoutSync
{
	PipelineStageFlags stages;
	AccessFlags src_access; // writes that must be made available when leaving the layout
	AccessFlags dst_access; // accesses that must be visible when entering the layout
};

LayoutSync get_layout_sync(ImageLayout layout)
{
	auto const shader_stages = PipelineStageBits::VertexShader | PipelineStageBits::FragmentShader | PipelineStageBits::ComputeShader;
	switch (layout)
	{
	case ImageLayout::Undefined:
	case ImageLayout::Preinitialized:
		return { PipelineStageBits::TopOfPipe, AccessBits::None, AccessBits::None };
	case ImageLayout::General:
		return { PipelineStageBits::AllCommands, AccessBits::MemoryWrite, AccessBits::MemoryRead | AccessBits::MemoryWrite };
	case ImageLayout::ColorAttachmentOptimal:
		return { PipelineStageBits::ColorAttachmentOutput, AccessBits::ColorAttachmentWrite, AccessBits::ColorAttachmentRead | AccessBits::ColorAttachmentWrite };
	case ImageLayout::DepthStencilAttachmentOptimal:
	case ImageLayout::DepthAttachmentOptimal:
	case ImageLayout::StencilAttachmentOptimal:
	case ImageLayout::AttachmentOptimal:
		return { PipelineStageBits::EarlyFragmentTests | PipelineStageBits::LateFragmentTests, AccessBits::DepthStencilAttachmentWrite, AccessBits::DepthStencilAttachmentRead | AccessBits::DepthStencilAttachmentWrite };
	case ImageLayout::DepthStencilReadOnlyOptimal:
	case ImageLayout::DepthReadOnlyOptimal:
	case ImageLayout::StencilReadOnlyOptimal:
	case ImageLayout::ReadOnlyOptimal:
		return { PipelineStageBits::EarlyFragmentTests | PipelineStageBits::LateFragmentTests | shader_stages, AccessBits::None, AccessBits::DepthStencilAttachmentRead | AccessBits::ShaderSampledRead };
	case ImageLayout::ShaderReadOnlyOptimal:
		return { shader_stages, AccessBits::None, AccessBits::ShaderSampledRead };
	case ImageLayout::TransferSrcOptimal:
		return { PipelineStageBits::AllTransfer, AccessBits::None, AccessBits::TransferRead };
	case ImageLayout::TransferDstOptimal:
		return { PipelineStageBits::AllTransfer, AccessBits::TransferWrite, AccessBits::TransferWrite };
	case ImageLayout::PresentSrc:
		return { PipelineStageBits::BottomOfPipe, AccessBits::None, AccessBits::None };
	}
	return { PipelineStageBits::AllCommands, AccessBits::MemoryWrite, AccessBits::MemoryRead | AccessBits::MemoryWrite };
}

} // namespace

void VulkanCommandBuffer::copy_buffer_to_image(BufferHandle const& src, uint64_t offset, ImageHandle const& dst, uint32_t mip, uint32_t layer)
{
	vk::BufferImageCopy region{
		.bufferOffset = offset,
		.imageSubresource = {
			.aspectMask = aspect_for_format(dst->get_format()),
			.mipLevel = mip,
			.baseArrayLayer = layer,
			.layerCount = 1
		},
		.imageExtent = { mip_extent(dst->get_width(), mip), mip_extent(dst->get_height(), mip), 1 }
	};
	get_vk_buffer().copyBufferToImage(cast_to<VulkanBufferRHI>(src)->get_buffer(), cast_to<VulkanImageRHI>(dst)->get_image(), vk::ImageLayout::eTransferDstOptimal, 1, &region);
}

void VulkanCommandBuffer::copy_image_to_buffer(ImageHandle const& src, uint32_t mip, uint32_t layer, BufferHandle const& dst, uint64_t offset)
{
	copy_image_to_buffer(src, mip, layer, Offset3D{ 0, 0, 0 }, Extent3D{ mip_extent(src->get_width(), mip), mip_extent(src->get_height(), mip), 1 }, dst, offset);
}

void VulkanCommandBuffer::copy_image_to_buffer(ImageHandle const& src, uint32_t mip, uint32_t layer, Offset3D texel_offset, Extent3D texel_extent, BufferHandle const& dst, uint64_t offset)
{
	vk::BufferImageCopy region{
		.bufferOffset = offset,
		.imageSubresource = {
			.aspectMask = aspect_for_format(src->get_format()),
			.mipLevel = mip,
			.baseArrayLayer = layer,
			.layerCount = 1
		},
		.imageOffset = { texel_offset.x, texel_offset.y, texel_offset.z },
		.imageExtent = { texel_extent.width, texel_extent.height, texel_extent.depth }
	};
	get_vk_buffer().copyImageToBuffer(cast_to<VulkanImageRHI>(src)->get_image(), vk::ImageLayout::eTransferSrcOptimal, cast_to<VulkanBufferRHI>(dst)->get_buffer(), 1, &region);
}

void VulkanCommandBuffer::copy_image(ImageHandle const& src, ImageHandle const& dst)
{
	vk::ImageSubresourceLayers const layers{
		.aspectMask = aspect_for_format(src->get_format()),
		.mipLevel = 0,
		.baseArrayLayer = 0,
		.layerCount = src->get_array_layers()
	};
	vk::ImageCopy region{
		.srcSubresource = layers,
		.dstSubresource = layers,
		.extent = { src->get_width(), src->get_height(), src->get_depth() }
	};
	get_vk_buffer().copyImage(cast_to<VulkanImageRHI>(src)->get_image(), vk::ImageLayout::eTransferSrcOptimal, cast_to<VulkanImageRHI>(dst)->get_image(), vk::ImageLayout::eTransferDstOptimal, 1, &region);
}

void VulkanCommandBuffer::transition(ImageHandle const& image, ImageLayout old_layout, ImageLayout new_layout, ImageSubresourceRange const& range)
{
	LayoutSync const src = get_layout_sync(old_layout);
	LayoutSync const dst = get_layout_sync(new_layout);

	vk::ImageAspectFlags aspect = rhi_flag_convert<vk::ImageAspectFlags>(range.aspect_mask);
	if (!aspect)
		aspect = aspect_for_format(image->get_format());

	vk::ImageMemoryBarrier2 barrier{
		.srcStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(src.stages),
		.srcAccessMask = rhi_flag_convert<vk::AccessFlags2>(src.src_access),
		.dstStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(dst.stages),
		.dstAccessMask = rhi_flag_convert<vk::AccessFlags2>(dst.dst_access),
		.oldLayout = rhi_flag_convert<vk::ImageLayout>(old_layout),
		.newLayout = rhi_flag_convert<vk::ImageLayout>(new_layout),
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = cast_to<VulkanImageRHI>(image)->get_image(),
		.subresourceRange = {
			.aspectMask = aspect,
			.baseMipLevel = range.base_mip_level,
			.levelCount = range.level_count,
			.baseArrayLayer = range.base_array_layer,
			.layerCount = range.layer_count
		}
	};
	get_vk_buffer().pipelineBarrier2(vk::DependencyInfo{
		.imageMemoryBarrierCount = 1,
		.pImageMemoryBarriers = &barrier
	});
}

void VulkanCommandBuffer::buffer_barrier(BufferHandle const& buffer, PipelineStageFlags src_stages, AccessFlags src_access, PipelineStageFlags dst_stages, AccessFlags dst_access)
{
	vk::BufferMemoryBarrier2 barrier{
		.srcStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(src_stages),
		.srcAccessMask = rhi_flag_convert<vk::AccessFlags2>(src_access),
		.dstStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(dst_stages),
		.dstAccessMask = rhi_flag_convert<vk::AccessFlags2>(dst_access),
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.buffer = cast_to<VulkanBufferRHI>(buffer)->get_buffer(),
		.offset = 0,
		.size = VK_WHOLE_SIZE
	};
	get_vk_buffer().pipelineBarrier2(vk::DependencyInfo{
		.bufferMemoryBarrierCount = 1,
		.pBufferMemoryBarriers = &barrier
	});
}

void VulkanCommandBuffer::reset_timestamps(TimestampPoolHandle const& pool, uint32_t first, uint32_t count)
{
	get_vk_buffer().resetQueryPool(cast_to<VulkanTimestampPoolRHI>(pool)->get(), first, count);
}

void VulkanCommandBuffer::write_timestamp(TimestampPoolHandle const& pool, uint32_t index, PipelineStageFlags stage)
{
	get_vk_buffer().writeTimestamp2(rhi_flag_convert<vk::PipelineStageFlags2>(stage), cast_to<VulkanTimestampPoolRHI>(pool)->get(), index);
}

vk::CommandBuffer VulkanCommandBuffer::get_vk_buffer() const
{
    return m_info->buffer;
}

void VulkanCommandBuffer::pipeline_barrier(ArrayProxy<MemoryBarrierInfo> memory_barriers, ArrayProxy<BufferMemoryBarrierDesc> buffer_barriers, ArrayProxy<ImageMemoryBarrierDesc> image_barriers)
{
	vk::CommandBuffer cb = get_vk_buffer();

	std::vector<vk::BufferMemoryBarrier2> vk_buffer_barriers = buffer_barriers
		| std::ranges::views::transform([](BufferMemoryBarrierDesc const& barrier) {
		return vk::BufferMemoryBarrier2{

			.srcStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(barrier.src_stages),
			.srcAccessMask = rhi_flag_convert<vk::AccessFlags2>(barrier.src_access),
			.dstStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(barrier.dst_stages),
			.dstAccessMask = rhi_flag_convert<vk::AccessFlags2>(barrier.dst_access),
			.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.buffer = std::static_pointer_cast<VulkanBufferRHI>(barrier.buffer)->get_buffer(),
			.offset = barrier.offset,
			.size = barrier.size
		};
			})
		| std::ranges::to<std::vector<vk::BufferMemoryBarrier2>>();

	std::vector<vk::ImageMemoryBarrier2> vk_image_barriers = image_barriers | std::ranges::views::transform([](ImageMemoryBarrierDesc const& barrier) {
		return vk::ImageMemoryBarrier2{
			.srcStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(barrier.src_stages),
			.srcAccessMask = rhi_flag_convert<vk::AccessFlags2>(barrier.src_access),
			.dstStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(barrier.dst_stages),
			.dstAccessMask = rhi_flag_convert<vk::AccessFlags2>(barrier.dst_access),
			.oldLayout = rhi_flag_convert<vk::ImageLayout>(barrier.old_layout),
			.newLayout = rhi_flag_convert<vk::ImageLayout>(barrier.new_layout),
			.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.image = std::static_pointer_cast<VulkanImageRHI>(barrier.image)->get_image(),
			.subresourceRange = vk::ImageSubresourceRange{
				.aspectMask = rhi_flag_convert<vk::ImageAspectFlags>(barrier.subresource_range.aspect_mask),
				.baseMipLevel = barrier.subresource_range.base_mip_level,
				.levelCount = barrier.subresource_range.level_count,
				.baseArrayLayer = barrier.subresource_range.base_array_layer,
				.layerCount = barrier.subresource_range.layer_count,
			},
		};
		}) | std::ranges::to<std::vector<vk::ImageMemoryBarrier2>>();

	std::vector<vk::MemoryBarrier2> vk_memory_barriers = memory_barriers | std::ranges::views::transform([](MemoryBarrierInfo const& barrier) {
		return vk::MemoryBarrier2{
			.srcStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(barrier.src_stages),
			.srcAccessMask = rhi_flag_convert<vk::AccessFlags2>(barrier.src_access),
			.dstStageMask = rhi_flag_convert<vk::PipelineStageFlags2>(barrier.dst_stages),
			.dstAccessMask = rhi_flag_convert<vk::AccessFlags2>(barrier.dst_access)
		};
		}) | std::ranges::to<std::vector<vk::MemoryBarrier2>>();

	vk::DependencyInfo dependency_info{
		.dependencyFlags = vk::DependencyFlagBits::eByRegion,
		.memoryBarrierCount = (uint32_t)vk_memory_barriers.size(),
		.pMemoryBarriers = vk_memory_barriers.data(),
		.bufferMemoryBarrierCount = (uint32_t)vk_buffer_barriers.size(),
		.pBufferMemoryBarriers = vk_buffer_barriers.data(),
		.imageMemoryBarrierCount = (uint32_t)vk_image_barriers.size(),
		.pImageMemoryBarriers = vk_image_barriers.data()
	};
	cb.pipelineBarrier2(dependency_info);
}

void VulkanCommandBuffer::fill_buffer(BufferHandle buffer, uint64_t offset, uint64_t size, uint32_t data)
{
	vk::CommandBuffer cb = get_vk_buffer();

	auto device = VulkanRHI::get()->get_device();
	auto vk_buffer = cast_to<VulkanBufferRHI>(buffer)->get_buffer();
	vkCmdFillBuffer(cb, vk_buffer, offset, size, data);
}

VulkanCommandBuffer::VulkanCommandBuffer(class VulkanRHI* context) : m_ctx(context)
, m_info(&context->internal_acquire_command_buffer())
{

}

bool VulkanCommandBuffer::is_valid() const
{
    return m_ctx != nullptr && m_info->buffer != nullptr && m_info->is_recording;
}

namespace
{

bool is_integer_format(ColorFormat format)
{
	return format == ColorFormat::R32Uint || format == ColorFormat::R16G16Uint;
}

vk::AttachmentLoadOp to_vk(LoadOp op)
{
	switch (op)
	{
	case LoadOp::Load:     return vk::AttachmentLoadOp::eLoad;
	case LoadOp::Clear:    return vk::AttachmentLoadOp::eClear;
	default:               return vk::AttachmentLoadOp::eDontCare;
	}
}

vk::AttachmentStoreOp to_vk(StoreOp op)
{
	return op == StoreOp::Store ? vk::AttachmentStoreOp::eStore : vk::AttachmentStoreOp::eDontCare;
}

vk::RenderingAttachmentInfo make_attachment_info(RenderingAttachment const& a, bool is_depth)
{
	auto image = cast_to<VulkanImageRHI>(a.image);

	vk::RenderingAttachmentInfo info{
		.imageView = image->get_subresource_view(a.mip_level, 1, a.base_layer, a.layer_count),
		.imageLayout = is_depth ? vk::ImageLayout::eDepthAttachmentOptimal : vk::ImageLayout::eColorAttachmentOptimal,
		.loadOp = to_vk(a.load_op),
		.storeOp = to_vk(a.store_op),
	};

	if (is_depth)
		info.clearValue = vk::ClearValue().setDepthStencil(vk::ClearDepthStencilValue(a.clear.depth, a.clear.stencil));
	else if (is_integer_format(a.image->get_format()))
		info.clearValue = vk::ClearValue().setColor(vk::ClearColorValue(std::array<uint32_t, 4>{ a.clear.color_u32[0], a.clear.color_u32[1], a.clear.color_u32[2], a.clear.color_u32[3] }));
	else
		info.clearValue = vk::ClearValue().setColor(vk::ClearColorValue(a.clear.color[0], a.clear.color[1], a.clear.color[2], a.clear.color[3]));

	if (a.resolve_image)
	{
		auto resolve = cast_to<VulkanImageRHI>(a.resolve_image);
		info.resolveMode = is_depth || is_integer_format(a.image->get_format()) ? vk::ResolveModeFlagBits::eSampleZero : vk::ResolveModeFlagBits::eAverage;
		info.resolveImageView = resolve->get_subresource_view(a.resolve_mip_level, 1, a.resolve_base_layer, a.layer_count);
		info.resolveImageLayout = info.imageLayout;
	}
	return info;
}

} // namespace

void VulkanCommandBuffer::begin_render_pass( struct RenderingBeginInfo const& render_pass_info)
{
	vk::CommandBuffer cb = get_vk_buffer();

	// Gather the attachments: the new-style description if present, else the legacy single colour + depth fields.
	std::vector<RenderingAttachment> colors = render_pass_info.color_attachments;
	RenderingAttachment depth = render_pass_info.depth_attachment;

	const bool uses_new_style = !colors.empty() || depth.image;
	if (!uses_new_style)
	{
		if (render_pass_info.color_image)
		{
			RenderingAttachment color;
			color.image = render_pass_info.color_image;
			color.load_op = render_pass_info.clear_color ? LoadOp::Clear : LoadOp::Load;
			for (int i = 0; i < 4; ++i)
				color.clear.color[i] = render_pass_info.legacy_clear_color[i];
			colors.push_back(color);
		}
		if (render_pass_info.depth_image)
		{
			depth.image = render_pass_info.depth_image;
			depth.load_op = render_pass_info.clear_depth ? LoadOp::Clear : LoadOp::Load;
		}
	}

	std::vector<vk::RenderingAttachmentInfo> color_infos;
	color_infos.reserve(colors.size());
	for (auto const& color : colors)
		color_infos.push_back(make_attachment_info(color, false));

	const bool has_depth = depth.image != nullptr;
	vk::RenderingAttachmentInfo depth_info;
	if (has_depth)
		depth_info = make_attachment_info(depth, true);

	cb.beginRendering({
		.renderArea{.extent{.width = render_pass_info.width, .height = render_pass_info.height }},
		.layerCount = render_pass_info.layer_count,
		.colorAttachmentCount = static_cast<uint32_t>(color_infos.size()),
		.pColorAttachments = color_infos.data(),
		.pDepthAttachment = has_depth ? &depth_info : nullptr
		});
}

void VulkanCommandBuffer::end_render_pass()
{
	vk::CommandBuffer cb = get_vk_buffer();
	cb.endRendering();
}

void VulkanCommandBuffer::set_viewport(uint32_t first_viewport, ArrayProxy<Viewport> viewports)
{
	vk::CommandBuffer cb = get_vk_buffer();

	auto vp = viewports | std::ranges::views::transform([](Viewport const& viewport) {
		return vk::Viewport{
			.x = viewport.x,
			.y = viewport.y,
			.width = viewport.width,
			.height = viewport.height,
			.minDepth = viewport.minDepth,
			.maxDepth = viewport.maxDepth
		};
		}) | std::ranges::to<std::vector<vk::Viewport>>();

	cb.setViewport(first_viewport, vp);
}

void VulkanCommandBuffer::set_scissor(uint32_t first_scissor, ArrayProxy<Rect2D> scissors)
{
	vk::CommandBuffer cb = get_vk_buffer();

	auto vk_scissors = scissors | std::ranges::views::transform([](Rect2D const& scissor) {
		return vk::Rect2D{
			.offset{scissor.x, scissor.y},
			.extent{scissor.width, scissor.height}
		};
		}) | std::ranges::to<std::vector<vk::Rect2D>>();
	cb.setScissor(first_scissor, vk_scissors);
}

void VulkanCommandBuffer::begin_command_buffer()
{
	vk::CommandBuffer cb = get_vk_buffer();

	m_pipeline_bound = false;
	m_debug_label_depth = 0;

	chk(cb.reset());
	chk(cb.begin(vk::CommandBufferBeginInfo{
		.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit
		}));
}

void VulkanCommandBuffer::end_command_buffer()
{
#if GFX_ENABLE_DEBUG_LABELS
	assert(m_debug_label_depth == 0);
#endif
	vk::CommandBuffer cb = get_vk_buffer();
	chk(cb.end());
	const_cast<VulkanRHI::CommandBufferInfo*>(m_info)->is_recording = false;
}

void VulkanCommandBuffer::push_debug_label(std::string_view label_name)
{
#if GFX_ENABLE_DEBUG_LABELS
	vk::CommandBuffer cb = get_vk_buffer();
	std::string const label_str(label_name);

	cb.beginDebugUtilsLabelEXT(vk::DebugUtilsLabelEXT{
		.pLabelName = label_str.c_str()
		});
	++m_debug_label_depth;
#else
	(void)label_name;
#endif
}

void VulkanCommandBuffer::pop_debug_label()
{
#if GFX_ENABLE_DEBUG_LABELS
	assert(m_debug_label_depth > 0);
	--m_debug_label_depth;
	vk::CommandBuffer cb = get_vk_buffer();
	cb.endDebugUtilsLabelEXT();
#endif
}

void VulkanCommandBuffer::insert_debug_label(std::string_view label_name)
{
#if GFX_ENABLE_DEBUG_LABELS
	vk::CommandBuffer cb = get_vk_buffer();
	std::string const label_str(label_name);

	cb.insertDebugUtilsLabelEXT(vk::DebugUtilsLabelEXT{
		.pLabelName = label_str.c_str()
		});
#else
	(void)label_name;
#endif
}

}
