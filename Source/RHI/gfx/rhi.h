#pragma once

#ifndef GFX_ENABLE_DEBUG_LABELS
#define GFX_ENABLE_DEBUG_LABELS 1
#endif

#define GXF_API_UNDEFINED 0 
#define GFX_API_VULKAN 1 

#ifndef GFX_API
#error "GFX_API not defined! Please define GFX_API to a supported value (e.g. #define GFX_API GFX_API_VULKAN)"
#endif

#include "gfx_prelude.h"
#include "gfx_flags.h"
#include "gfx_types.h"

#include "rhi_core/array_proxy.h"

static constexpr uint32_t g_maxFramesInFlight = 2;

// Convenience types 
namespace gfx
{


using ImageHandle = std::shared_ptr<class IRHIImage>;
using BufferHandle = std::shared_ptr<class IRHIBuffer>;
using PipelineHandle = std::shared_ptr<class IRHIPipeline>;
using BindGroupHandle = std::shared_ptr<class IRHIBindGroup>;
using SwapchainHandle = std::shared_ptr<class IRHISwapchain>;
using CommandBufferHandle = std::shared_ptr<class ICommandBuffer>;
using SamplerHandle = std::shared_ptr<class IRHISampler>;
using TimestampPoolHandle = std::shared_ptr<class IRHITimestampPool>;

class IRHISampler
{
public:
    virtual ~IRHISampler() = default;
};

class IRHIBuffer
{
public:
    virtual ~IRHIBuffer() = default;
};

// A pool of GPU timestamp queries. Create with RHI::create_timestamp_pool().
class IRHITimestampPool
{
public:
    virtual ~IRHITimestampPool() = default;
    virtual uint32_t get_count() const = 0;
};

class IRHISwapchain 
{

public:
    virtual ~IRHISwapchain() = default;

    virtual int32_t begin_frame() = 0;
    virtual ColorFormat get_color_format() const = 0;
    virtual uint32_t get_image_count() const = 0;
    virtual bool requires_update() const = 0;
    virtual ImageHandle const& get_rhi_image() const = 0;

    virtual uint32_t get_width() const = 0;
    virtual uint32_t get_height() const = 0;
};

// Describes the layout of a bind group within a pipeline.
struct PipelineBindGroup
{
    BindGroupType type;
    ShaderStageFlags stages = ShaderStageFlagBits::None;
    uint32_t binding = 0;
    uint32_t count = 1;
    bool is_variable = false;
};

// Describes the attachments of a pipeline
struct PipelineAttachments
{
    std::vector<ColorFormat> color_formats;
    ColorFormat depth_format = ColorFormat::Undefined;
};

// Describes push constant within a pipeline
struct PipelinePushConstantRange
{
    ShaderStageFlags stages = ShaderStageFlagBits::None;
    uint32_t offset = 0;
    uint32_t size = 0;
};

// One attribute of a vertex, read from vertex buffer binding 0.
struct VertexAttribute
{
    uint32_t location = 0;
    VertexFormat format = VertexFormat::Float3;
    uint32_t offset = 0;
    // Vertex buffer binding this attribute reads from. Must exist in PipelineDesc::vertex_bindings if that is used.
    uint32_t binding = 0;
};

// One vertex buffer binding (PipelineDesc::vertex_bindings).
struct VertexBinding
{
    uint32_t binding = 0;
    uint32_t stride = 0;
    VertexInputRate input_rate = VertexInputRate::Vertex;
};

// Layout of the vertices in vertex buffer binding 0.
struct VertexInputLayout
{
    uint32_t stride = 0;
    std::vector<VertexAttribute> attributes;
};

// Creation info for graphics pipelines
struct PipelineDesc
{
    // Owned: the pipeline keeps its desc to rebuild itself on shader reload, outliving the caller.
    std::string debug_name = {};

    // Shaders registered with the ShaderCache (shader_cache.h). Leave unused stages invalid.
    // #TODO: Implement additional shader stages
    ShaderHandle vs_shader;
    ShaderHandle ps_shader;
    ShaderHandle cs_shader;

    PipelineAttachments attachments;
    std::vector<PipelineBindGroup> bind_groups;
    std::vector<PipelinePushConstantRange> push_constants;

    // #TODO: Implement vertex input information
    bool use_vertex_inputs = true;
    bool do_depth_test = true;
    bool do_depth_write = true;
    bool do_face_culling = true;

    // Only used when use_vertex_inputs is true. Empty attributes means the default gfx::Vertex layout.
    VertexInputLayout vertex_layout;

    // Standard alpha blending on the colour attachment: src * src_alpha + dst * (1 - src_alpha).
    bool do_alpha_blend = false;
    bool use_resource_heap = false;

    // Depth. do_depth_test / do_depth_write above still apply.
    CompareOp depth_compare_op = CompareOp::LessOrEqual;
    bool depth_bias_enable = false;
    float depth_bias_constant = 0.0f;
    float depth_bias_slope = 0.0f;
    float depth_bias_clamp = 0.0f;

    // Rasterisation. do_face_culling = false overrides cull_mode with None.
    CullMode cull_mode = CullMode::Back;
    FrontFace front_face = FrontFace::CounterClockwise;
    PrimitiveTopology topology = PrimitiveTopology::TriangleList;
    // 1, 2, 4, 8, ...
    uint32_t sample_count = 1;

    // Applied to every colour attachment. Opaque with do_alpha_blend = true behaves as Alpha.
    BlendPreset blend_preset = BlendPreset::Opaque;
    // ColorWriteMask bits per colour attachment; empty (or missing entries) means All.
    std::vector<uint8_t> color_write_masks;

    // Used when use_vertex_inputs and non-empty: one entry per vertex buffer binding, with the attributes in
    // vertex_layout.attributes picking their binding. Empty means the single binding 0 of vertex_layout.
    std::vector<VertexBinding> vertex_bindings;

    // Builds the set 0 layout as a push descriptor layout from the SPIR-V reflection of all stages (stage
    // flags merged); bind_groups is ignored. Write it with ICommandBuffer::push_descriptors.
    bool use_push_descriptors = false;
};

struct ImageDesc
{
    std::string_view debug_name;

    // Cube: width/height are the size of one face.
    ImageType type = ImageType::Image2D;

    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;

    uint32_t mip_levels = 1;

    ColorFormat format = ColorFormat::Undefined;
    ImageUsageFlags usage = (ImageUsageFlags)0;
    ImageLayout initial_layout = ImageLayout::Undefined;

    bool create_view = true;

    // 2D array layers (ignored for Cube, which always has 6).
    uint32_t array_layers = 1;
    // MSAA sample count: 1, 2, 4, 8, ... Needs mip_levels == 1.
    uint32_t sample_count = 1;
};

struct BindGroupBinding
{
    BindGroupType type;
    uint32_t count = 1;
    bool is_variable = false;

    // #TODO: How to abstract this nicely? 
    BufferHandle buffer;

    // #TODO: Is this the right way to pass this information?
    std::vector<ImageHandle> images;

    // Only used for BindGroupType::Sampler.
    std::vector<SamplerHandle> samplers;
};

struct BindGroupCreateInfo
{
    IRHIPipeline* pipeline;

    std::vector<BindGroupBinding> bindings;
};



struct ImageSubresourceRange
{
	ImageAspectFlags aspect_mask = ImageAspectBits::None;
	uint32_t base_mip_level = 0;
	uint32_t level_count = 1;
	uint32_t base_array_layer = 0;
	uint32_t layer_count = 1;
};

struct BufferMemoryBarrierDesc
{
	PipelineStageFlags src_stages = PipelineStageBits::None;
	AccessFlags        src_access = AccessBits::None;
	PipelineStageFlags dst_stages = PipelineStageBits::None;
	AccessFlags        dst_access = AccessBits::None;

	BufferHandle buffer = nullptr;
	uint64_t     offset = 0;
	uint64_t     size = VK_WHOLE_SIZE;
};

struct ImageMemoryBarrierDesc
{
	PipelineStageFlags src_stages = PipelineStageBits::None;
	AccessFlags        src_access = AccessBits::None;

	PipelineStageFlags dst_stages = PipelineStageBits::None;
	AccessFlags        dst_access = AccessBits::None;

	ImageLayout old_layout = ImageLayout::Undefined;
	ImageLayout new_layout = ImageLayout::Undefined;

	// #TODO: Replace with ImageHandle once IRHIImage abstraction exists
	ImageSubresourceRange subresource_range;

	ImageHandle image = nullptr;
};

struct MemoryBarrierInfo
{
	PipelineStageFlags src_stages = PipelineStageBits::None;
	AccessFlags        src_access = AccessBits::None;

	PipelineStageFlags dst_stages = PipelineStageBits::None;
	AccessFlags        dst_access = AccessBits::None;
};


struct SwapchainDesc
{
    // Used to create the surface, if nullptr will use the main window used to intialize the RHI. 
    NativeWindow* window = nullptr;

	// #UNUSED
	bool enable_vsync = false;

	// Preferred color format, swapchain can end up not supporting this.
	ColorFormat color_format = ColorFormat::B8G8R8A8Srgb;
};

struct BufferDesc
{
	std::string_view debug_name;

	uint64_t size = 0;
	BufferUsageFlags usage_flags = (BufferUsageFlags)0;
	BufferAllocationFlags allocation_flags = (BufferAllocationFlags)0;
};

struct SamplerDesc
{
    // Use as max_lod to allow every mip level.
    static constexpr float LodClampNone = 1000.0f;

    std::string_view debug_name;

    SamplerFilter min_filter = SamplerFilter::Linear;
    SamplerFilter mag_filter = SamplerFilter::Linear;
    SamplerMipmapMode mipmap_mode = SamplerMipmapMode::Linear;

    SamplerAddressMode address_u = SamplerAddressMode::Repeat;
    SamplerAddressMode address_v = SamplerAddressMode::Repeat;
    SamplerAddressMode address_w = SamplerAddressMode::Repeat;
    // Only used with SamplerAddressMode::ClampToBorder.
    SamplerBorderColor border_color = SamplerBorderColor::OpaqueBlack;

    float mip_lod_bias = 0.0f;
    float min_lod = 0.0f;
    float max_lod = LodClampNone;

    // 0 or 1 turns anisotropic filtering off. Clamped to the device limit.
    float max_anisotropy = 0.0f;

    // Depth compare (shadow maps): the sample returns the result of `ref <compare_op> texel`.
    bool compare_enable = false;
    CompareOp compare_op = CompareOp::Never;
};

// Value an attachment is cleared to when its load_op is LoadOp::Clear.
struct ClearValue
{
    float color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    uint32_t color_u32[4] = { 0, 0, 0, 0 };
    float depth = 1.0f;
    uint32_t stencil = 0;
};

// One colour or depth attachment of a render pass.
struct RenderingAttachment
{
    ImageHandle image;
    // Which mip level and array layer(s) of the image are rendered to. layer_count > 1 gives a layered target
    // (select the layer in the shader), layer_count == 1 renders into the single layer base_layer.
    uint32_t mip_level = 0;
    uint32_t base_layer = 0;
    uint32_t layer_count = 1;

    LoadOp load_op = LoadOp::Clear;
    StoreOp store_op = StoreOp::Store;
    ClearValue clear;

    // MSAA: when set, `image` is the multisampled target and is resolved into this single-sample image.
    ImageHandle resolve_image;
    uint32_t resolve_mip_level = 0;
    uint32_t resolve_base_layer = 0;
};

struct RenderingBeginInfo
{
	uint32_t width = 0; 
	uint32_t height = 0;

	// Render target, either an image or the current swapchain image (swapchain->get_rhi_image()).
	ImageHandle color_image;
	// Optional, nullptr renders without a depth attachment.
	ImageHandle depth_image;

    bool clear_color = true;
    bool clear_depth = true;

    // New-style description. When color_attachments is non-empty or depth_attachment.image is set it is used
    // instead of the color_image/depth_image/clear_* fields above (depth-only passes: leave colour empty).
    std::vector<RenderingAttachment> color_attachments;
    RenderingAttachment depth_attachment;
    // Number of layers rendered (> 1 for layered / multiview-less layered rendering). Normally 1.
    uint32_t layer_count = 1;

    // Clear colour used by the legacy color_image path when clear_color is true.
    float legacy_clear_color[4] = { 0.1f, 0.1f, 0.3f, 1.0f };
};

// One descriptor written by ICommandBuffer::push_descriptors.
struct PushDescriptorWrite
{
    uint32_t binding = 0;
    uint32_t array_element = 0;
    // UniformBuffer, StorageBuffer, SampledImage, StorageImage, CombinedImageSampler or Sampler.
    BindGroupType type = BindGroupType::UniformBuffer;

    // Buffer types. Offset and range in bytes; range 0 means the rest of the buffer after offset.
    BufferHandle buffer;
    uint64_t buffer_offset = 0;
    uint64_t buffer_range = 0;

    // Image types (and CombinedImageSampler). The view is the image's own view. `layout` is the layout the
    // image is in when the draw executes.
    ImageHandle image;
    ImageLayout layout = ImageLayout::ShaderReadOnlyOptimal;

    // Sampler and CombinedImageSampler.
    SamplerHandle sampler;
};

struct ImageRangeDesc
{
    uint64_t buffer_offset = 0;

    // Layout of the source data in the buffer, in texels. 0 means tightly packed.
    uint32_t buffer_row_length = 0;
    uint32_t buffer_image_height = 0;

    // Only base_mip_level, base_array_layer and layer_count are used; a copy targets one mip level.
    ImageSubresourceRange subresource_range;

    Offset3D image_offset = { 0, 0, 0 };
    Extent3D image_extent = { 0, 0, 1 };
};

class IRHIPipeline {

public:
	virtual ~IRHIPipeline() = default;

	// False while the pipeline couldn't be built (e.g. a shader failed to compile). The handle stays usable,
	// so a shader reload can still fix it; until then command buffers skip its binds, draws and dispatches.
	virtual bool is_valid() const = 0;

	// One bit per set-0 binding index that the pipeline's push-descriptor layout contains (bit N = binding N).
	// 0 for pipelines not built with PipelineDesc::use_push_descriptors. Binding indices must be < 64.
	virtual uint64_t get_push_descriptor_binding_mask() const = 0;
};

class IRHIImage
{
public:
	virtual ~IRHIImage() = default;

    virtual uint32_t get_width() const = 0;
    virtual uint32_t get_height() const = 0;
    virtual uint32_t get_depth() const = 0;

    virtual gfx::ColorFormat get_format() const = 0;

    virtual uint32_t get_mip_levels() const { return 1; }
    virtual uint32_t get_array_layers() const { return 1; }
    virtual uint32_t get_sample_count() const { return 1; }
};

class IRHIBindGroup
{
public:
	virtual ~IRHIBindGroup() = default;
};

// One descriptor written into a resource heap slot by RHI::write_resource_descriptors().
struct ResourceDescriptorWrite
{
    // SampledImage, StorageImage, UniformBuffer, StorageBuffer, or Sampler (written into a sampler heap).
    BindGroupType type = BindGroupType::SampledImage;

    // Image types only.
    ImageHandle image;

    // Buffer types only. Offset and size in bytes; size 0 means the rest of the buffer after offset.
    BufferHandle buffer;
    uint64_t buffer_offset = 0;
    uint64_t buffer_size = 0;

    // Sampler type only. The heap must then be a sampler heap.
    SamplerHandle sampler;

    // Destination: the heap buffer (created mapped) and the byte offset of the slot inside it.
    BufferHandle heap;
    uint64_t heap_offset = 0;
};

// Binds a range of a buffer as a descriptor heap. The buffer needs BufferUsageBits::DescriptorHeap and
// BufferUsageBits::ShaderDeviceAddress. Offsets and sizes in bytes.
struct HeapBindInfo
{
    BufferHandle heap;
    // Start of the heap inside the buffer. Must be a multiple of the heap alignment in DeviceProperties.
    uint64_t offset = 0;
    // 0 means the rest of the buffer after offset.
    uint64_t size = 0;

    // Part of the heap the driver keeps for itself, relative to the heap start. reserved_range_size must
    // be at least the min reserved range in DeviceProperties.
    uint64_t reserved_range_offset = 0;
    uint64_t reserved_range_size = 0;
};

class ICommandBuffer
{
public:
    virtual ~ICommandBuffer() {};

	// Descriptor heaps stay bound for the rest of the command buffer, across pipeline binds.
	virtual void bind_resource_heap(HeapBindInfo const& bind_info) = 0;
	virtual void bind_sampler_heap(HeapBindInfo const& bind_info) = 0;

	virtual void set_push_constant(PipelineHandle const& pipeline, ShaderStageFlags shader_stages, uint32_t offset, uint32_t size, const void* data) = 0;

	virtual void bind(PipelineHandle const& pipeline, BindGroupHandle const& bind_group) = 0;
	// Pushes descriptors into set 0 of `pipeline`, which must be built with PipelineDesc::use_push_descriptors.
	virtual void push_descriptors(PipelineHandle const& pipeline, ArrayProxy<PushDescriptorWrite> writes) = 0;
	virtual void bind_index_buffer(BufferHandle buffer, uint64_t offset, IndexType index_type = IndexType::U16) = 0;
	virtual void bind_vertex_buffers(uint32_t first_binding, ArrayProxy<BufferHandle> buffers, ArrayProxy<uint64_t> offsets) = 0;

    virtual void draw(uint64_t vertex_count, uint32_t instance_count, uint64_t first_vertex, uint64_t first_instance) = 0;
	virtual void draw_indexed(uint64_t index_count, uint32_t instance_count, uint64_t first_index, uint64_t vertex_offset, uint64_t first_instance) = 0;
	virtual void dispatch(uint32_t count_x, uint32_t count_y, uint32_t count_z) = 0;
	virtual void draw_indirect(BufferHandle const& draw_arg_buffer, uint32_t offset = 0, uint32_t count = 1, uint32_t stride = 0) = 0;

	virtual void pipeline_barrier(ArrayProxy<MemoryBarrierInfo> memory_barriers, ArrayProxy<BufferMemoryBarrierDesc> buffer_barriers, ArrayProxy<ImageMemoryBarrierDesc> image_barriers) = 0;
	virtual void fill_buffer(BufferHandle buffer, uint64_t offset, uint64_t size, uint32_t data) = 0;

    virtual	void update_buffer(BufferHandle const& buffer, uint64_t offset, uint64_t size, const void* data) = 0;
    virtual void copy_buffer(BufferHandle const& src, uint64_t src_offset, BufferHandle const& dst, uint64_t dst_offset, uint64_t size) = 0;
    virtual void copy_to_image(BufferHandle const& buffer, ImageHandle const& image, ImageLayout image_layout, ArrayProxy<ImageRangeDesc> ranges) = 0;

	// Copies. The caller does the layout transitions: sources must be in ImageLayout::TransferSrcOptimal and
	// destinations in ImageLayout::TransferDstOptimal (buffers need TransferSrc / TransferDst usage).
	// Copies the whole of one mip level / array layer of dst from tightly packed data in src at `offset`.
	virtual void copy_buffer_to_image(BufferHandle const& src, uint64_t offset, ImageHandle const& dst, uint32_t mip, uint32_t layer) = 0;
	// Copies the whole of one mip level / array layer of src into dst at `offset`, tightly packed.
	virtual void copy_image_to_buffer(ImageHandle const& src, uint32_t mip, uint32_t layer, BufferHandle const& dst, uint64_t offset) = 0;
	// Same, for a region of texels (e.g. a single texel for picking readback).
	virtual void copy_image_to_buffer(ImageHandle const& src, uint32_t mip, uint32_t layer, Offset3D texel_offset, Extent3D texel_extent, BufferHandle const& dst, uint64_t offset) = 0;
	// Copies mip 0, all array layers of src into dst. Both images must have the same size and format.
	virtual void copy_image(ImageHandle const& src, ImageHandle const& dst) = 0;

	// Layout transition for a range of an image. The stages and access masks (sync2) are derived from the two
	// layouts, so this is a conservative barrier. Leave range.aspect_mask empty to use the image's full aspect
	// (colour, or depth for depth formats). Use pipeline_barrier() for tighter, explicit control.
	virtual void transition(ImageHandle const& image, ImageLayout old_layout, ImageLayout new_layout, ImageSubresourceRange const& range) = 0;
	// Whole image: all mips and array layers.
	void transition(ImageHandle const& image, ImageLayout old_layout, ImageLayout new_layout)
	{
		transition(image, old_layout, new_layout, ImageSubresourceRange{ .aspect_mask = ImageAspectBits::None, .base_mip_level = 0, .level_count = image->get_mip_levels(), .base_array_layer = 0, .layer_count = image->get_array_layers() });
	}
	// Memory dependency on a whole buffer, e.g. compute shader write (UAV) -> later shader read (SRV).
	virtual void buffer_barrier(BufferHandle const& buffer, PipelineStageFlags src_stages, AccessFlags src_access, PipelineStageFlags dst_stages, AccessFlags dst_access) = 0;

	// GPU timestamps. Reset the queries before writing them again. `stage` is the pipeline stage after which the
	// timestamp is written.
	virtual void reset_timestamps(TimestampPoolHandle const& pool, uint32_t first, uint32_t count) = 0;
	virtual void write_timestamp(TimestampPoolHandle const& pool, uint32_t index, PipelineStageFlags stage = PipelineStageBits::BottomOfPipe) = 0;

	virtual void begin_render_pass(struct RenderingBeginInfo const& render_pass_info) = 0;
	virtual void end_render_pass() = 0;

	virtual void set_viewport(uint32_t first_viewport, ArrayProxy<Viewport> viewports) = 0;
	virtual void set_scissor(uint32_t first_scissor, ArrayProxy<Rect2D> scissors) = 0;

	virtual void begin_command_buffer() = 0;
	virtual void end_command_buffer() = 0;

	virtual void push_debug_label(std::string_view label_name) = 0;
	virtual void pop_debug_label() = 0;
	virtual void insert_debug_label(std::string_view label_name) = 0;

};

struct SubmitHandle
{
    uint32_t buffer_idx = 0;
    uint32_t submit_id = 0;

    SubmitHandle() = default;

    explicit SubmitHandle(uint64_t handle) : buffer_idx(uint32_t(handle & 0xffffffff)), submit_id(uint32_t(handle >> 32)) {
        assert(submit_id);
    }
    bool empty() const {
        return submit_id == 0;
    }
    uint64_t handle() const {
        return (uint64_t(submit_id) << 32) + buffer_idx;
    }
};
static_assert(sizeof(SubmitHandle) == sizeof(uint64_t));

// Limits and sizes reported by the selected GPU. Filled once during RHI::initialize().
struct DeviceProperties
{
    std::string device_name;
    uint32_t vendor_id = 0;
    bool is_discrete = false;

    uint32_t max_push_constants_size = 0;
    float max_sampler_anisotropy = 0.0f;
    uint64_t min_uniform_buffer_offset_alignment = 0;
    uint64_t min_storage_buffer_offset_alignment = 0;

    // Descriptor heaps. All values in bytes.
    struct DescriptorHeap
    {
        uint64_t resource_heap_alignment = 0;    // Alignment of a resource heap's start address.
        uint64_t sampler_heap_alignment = 0;     // Alignment of a sampler heap's start address.
        uint64_t max_resource_heap_size = 0;
        uint64_t max_sampler_heap_size = 0;
        uint64_t min_resource_heap_reserved_range = 0; // Part of the resource heap the driver keeps for itself.
        uint64_t min_sampler_heap_reserved_range = 0;  // Part of the sampler heap the driver keeps for itself.

        uint64_t image_descriptor_size = 0;
        uint64_t buffer_descriptor_size = 0;
        uint64_t sampler_descriptor_size = 0;
        uint64_t image_descriptor_alignment = 0;
        uint64_t buffer_descriptor_alignment = 0;
        uint64_t sampler_descriptor_alignment = 0;

        uint64_t max_push_data_size = 0;
    } descriptor_heap;
};

// Optional features that were enabled when the device was created.
struct DeviceFeatures
{
    bool descriptor_heap = false;
    bool sampler_anisotropy = false;
    bool shader_buffer_float32_atomic_add = false;
    bool pageable_device_local_memory = false;
};

// #TODO: 
// - Decide if swapchain should be exposed or hidden away inside of the RHI.  
// - Implement staging algorithm to intelligently upload buffers to the gpu using a staging buffer (if necessary) 
class RHI
{
public:
    static RHI* get();

    RHI() = default;
	virtual ~RHI() = default;

    virtual void initialize(NativeWindow& window) = 0;
    virtual void deinitialize() = 0;

    // #TODO: decide if this is the right way to do this or there is better options.
    virtual ColorFormat get_supported_depth_format(ArrayProxy<ColorFormat> candidates) const = 0;

    virtual DeviceProperties const& get_device_properties() const = 0;
    virtual DeviceFeatures const& get_device_features() const = 0;

    virtual SubmitHandle submit(CommandBufferHandle command_buffer, SwapchainHandle swapchain = nullptr) = 0;

    virtual void wait_idle() = 0;

    // True once the GPU has finished the submit. An empty handle is always ready.
    virtual bool is_ready(SubmitHandle handle) const = 0;
    // Blocks the CPU until the GPU has finished the submit.
    virtual void wait(SubmitHandle handle) = 0;

    // Creation & destruction functions
    virtual SwapchainHandle create_swapchain(SwapchainDesc const& create_info) = 0; 
    virtual BufferHandle    create_buffer(uint32_t size, BufferUsageFlags usage_flags, BufferAllocationFlags allocation_flags) { return create_buffer({.size = size, .usage_flags = usage_flags, .allocation_flags = allocation_flags}); }
    virtual BufferHandle    create_buffer(BufferDesc const& create_info) = 0;
    virtual ImageHandle     create_image(ImageDesc const& create_info) = 0;
    virtual PipelineHandle  create_pipeline(PipelineDesc const& create_info) = 0;
    // Rebuilds an existing pipeline in place from desc; the handle stays the same. The caller makes sure
    // the GPU no longer uses the old pipeline. Returns false, and keeps the old pipeline, on failure.
    virtual bool            recreate_pipeline(PipelineHandle const& pipeline, PipelineDesc const& desc) = 0;
    virtual BindGroupHandle create_bind_group(BindGroupCreateInfo const& create_info) = 0;
    virtual SamplerHandle   create_sampler(SamplerDesc const& create_info) = 0;

    // GPU timestamps. Write them with ICommandBuffer::write_timestamp. Use one pool per frame in flight.
    virtual TimestampPoolHandle create_timestamp_pool(uint32_t count) = 0;
    // Non-blocking. Copies `count` raw timestamps starting at `first` into `results` (results.size() >= count) and
    // returns true, or returns false without writing if any of them isn't available yet.
    virtual bool get_timestamp_results(TimestampPoolHandle const& pool, uint32_t first, uint32_t count, std::span<uint64_t> results) = 0;
    // Nanoseconds per timestamp tick.
    virtual double get_timestamp_period_ns() const = 0;

    virtual void destroy(SwapchainHandle const& handle) = 0;
    virtual void destroy(SamplerHandle const& sampler) = 0;
    virtual void destroy(BufferHandle const& buffer) = 0;
    virtual void destroy(ImageHandle const& image) = 0;
    virtual void destroy(BindGroupHandle const& bind_group) = 0;
    virtual void destroy(PipelineHandle const& handle)  = 0;


    // Buffer functionality
    virtual void  upload(BufferHandle const& buffer, uint64_t offset, uint64_t size, const void* data) = 0;
    virtual void* get_mapped_ptr(BufferHandle const& buffer) = 0;
    // Temporary mapping for host-visible buffers created without BufferAllocationBits::CreateMapped, e.g. to
    // write data once. Pair every map with an unmap; flush_mapped_memory before unmapping if not host-coherent.
    virtual void* map(BufferHandle const& buffer) = 0;
    virtual void  unmap(BufferHandle const& buffer) = 0;
    virtual void  flush_mapped_memory(BufferHandle const& buffer, size_t offset, size_t size) = 0;
    // Call before the CPU reads GPU-written memory. Does nothing on host-coherent memory.
    virtual void  invalidate_mapped_memory(BufferHandle const& buffer, size_t offset, size_t size) = 0;
    virtual uint64_t get_gpu_address(BufferHandle const& buffer) const = 0;

    // Image functionality 
    // Copies `size` bytes of `data` into one mip level of `image` and blocks until the GPU is done.
    // Discards the target mip's old contents and leaves it ReadOnlyOptimal for fragment shader reads.
    virtual void upload(ImageHandle const& image, ImageSubresourceRange const& range, const void* data, uint64_t size) = 0;

    // Bind groups & descriptor management
    virtual void update_bind_group(BindGroupHandle const& bind_group, uint32_t dst_binding, std::vector<BindGroupBinding> bindings) = 0;

    // Descriptor heaps: writes descriptors straight into mapped heap memory from the CPU. The GPU sees
    // the writes at the next submit. The caller makes sure no in-flight work still reads those slots.
    virtual void write_resource_descriptors(ArrayProxy<ResourceDescriptorWrite> writes) = 0;

    // Swapchain functionality
    virtual void recreate_swapchain(SwapchainHandle const& handle) = 0;

    // Command buffer functionality
    virtual CommandBufferHandle acquire_command_buffer() = 0;


};

extern std::shared_ptr<RHI> g_RHI;

} // namespace gfx
