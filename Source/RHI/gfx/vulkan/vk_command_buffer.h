#pragma once
#include "gfx/rhi.h"
#include "vk_rhi.h"

namespace gfx
{


class VulkanRHI;

class VulkanCommandBuffer final : public ICommandBuffer
{
public:
	VulkanCommandBuffer(VulkanRHI* context);
	virtual ~VulkanCommandBuffer() {};

	bool is_valid() const;

	void begin_render_pass(struct RenderingBeginInfo const& render_pass_info) override;
	void end_render_pass() override;

	void set_viewport(uint32_t first_viewport, ArrayProxy<Viewport> viewports) override;
	void set_scissor(uint32_t first_scissor, ArrayProxy<Rect2D> scissors) override;

	void begin_command_buffer() override;
	void end_command_buffer() override;

	void push_debug_label(std::string_view label_name) override;
	void pop_debug_label() override;
	void insert_debug_label(std::string_view label_name) override;

	void pipeline_barrier(ArrayProxy<MemoryBarrierInfo> memory_barriers, ArrayProxy<BufferMemoryBarrierDesc> buffer_barriers, ArrayProxy<ImageMemoryBarrierDesc> image_barriers) override;
	void fill_buffer(BufferHandle buffer, uint64_t offset, uint64_t size, uint32_t data) override;

	// APIs to be made public and abstracted away
	void set_push_constant(PipelineHandle const& pipeline, ShaderStageFlags shader_stages, uint32_t offset, uint32_t size, const void* data) override;

	void bind_resource_heap(HeapBindInfo const& bind_info) override;
	void bind_sampler_heap(HeapBindInfo const& bind_info) override;

	void bind(PipelineHandle const& pipeline, BindGroupHandle const& bind_group) override;
	void push_descriptors(PipelineHandle const& pipeline, ArrayProxy<PushDescriptorWrite> writes) override;
	void bind_index_buffer(BufferHandle buffer, uint64_t offset, IndexType index_type = IndexType::U16) override;
	void bind_vertex_buffers(uint32_t first_binding, ArrayProxy<BufferHandle> buffers, ArrayProxy<uint64_t> offsets) override;

	void draw(uint64_t vertex_count, uint32_t instance_count, uint64_t first_vertex, uint64_t first_instance) override;
	void draw_indexed(uint64_t index_count, uint32_t instance_count, uint64_t first_index, uint64_t vertex_offset, uint64_t first_instance) override;
	void dispatch(uint32_t count_x, uint32_t count_y, uint32_t count_z) override;
	void draw_indirect(BufferHandle const& draw_arg_buffer, uint32_t offset = 0, uint32_t count = 1, uint32_t stride = 0) override;

	void update_buffer(BufferHandle const& buffer, uint64_t offset, uint64_t size, const void* data) override;
	void copy_buffer(BufferHandle const& src, uint64_t src_offset, BufferHandle const& dst, uint64_t dst_offset, uint64_t size) override;
    void copy_to_image(BufferHandle const& buffer, ImageHandle const& image, ImageLayout image_layout, ArrayProxy<ImageRangeDesc> ranges) override;

	void copy_buffer_to_image(BufferHandle const& src, uint64_t offset, ImageHandle const& dst, uint32_t mip, uint32_t layer) override;
	void copy_image_to_buffer(ImageHandle const& src, uint32_t mip, uint32_t layer, BufferHandle const& dst, uint64_t offset) override;
	void copy_image_to_buffer(ImageHandle const& src, uint32_t mip, uint32_t layer, Offset3D texel_offset, Extent3D texel_extent, BufferHandle const& dst, uint64_t offset) override;
	void copy_image(ImageHandle const& src, ImageHandle const& dst) override;

	using ICommandBuffer::transition;
	void transition(ImageHandle const& image, ImageLayout old_layout, ImageLayout new_layout, ImageSubresourceRange const& range) override;
	void buffer_barrier(BufferHandle const& buffer, PipelineStageFlags src_stages, AccessFlags src_access, PipelineStageFlags dst_stages, AccessFlags dst_access) override;

	void reset_timestamps(TimestampPoolHandle const& pool, uint32_t first, uint32_t count) override;
	void write_timestamp(TimestampPoolHandle const& pool, uint32_t index, PipelineStageFlags stage = PipelineStageBits::BottomOfPipe) override;

	vk::CommandBuffer get_vk_buffer() const;

private:
	VulkanRHI* m_ctx = nullptr;
	VulkanRHI::CommandBufferInfo const* m_info = nullptr;

	// False after bind() was given a pipeline that isn't built; draws and dispatches are skipped until the
	// next valid bind, so they never run with no pipeline or with the previously bound one.
	bool m_pipeline_bound = false;
	uint32_t m_debug_label_depth = 0;

	friend class VulkanRHI;
};

}