#pragma once
#include "gfx/rhi.h"
#include "vk_rhi_types.h"
#include "gfx/gfx_types.h"

#include "vk_traits.h"

#include <array>
#include <map>
#include <mutex>
#include "rhi_core/core_assert.h"

namespace gfx
{

class VulkanBindGroupRHI final : public IRHIBindGroup
{
public:
    void create(BindGroupCreateInfo const& create_info);
    void destroy();

    vk::DescriptorSet get() const { return m_set; }
private:
    // #TODO: Figure out a good way to ensure this is always the max amount of frames
    vk::DescriptorSet m_set;

    friend class VulkanRHI;
};

class VulkanSamplerRHI final : public IRHISampler
{
public:
    void create(SamplerDesc const& create_info);
    void destroy();

    vk::Sampler get() const { return m_sampler; }
    // Kept because descriptor heaps write samplers from their create info (vkWriteSamplerDescriptorsEXT),
    // not from a VkSampler handle.
    vk::SamplerCreateInfo const& get_create_info() const { return m_create_info; }

private:
    vk::Sampler m_sampler;
    vk::SamplerCreateInfo m_create_info;
};

class VulkanPipelineRHI : public IRHIPipeline
{
public:
    // Private API
    vk::DescriptorSetLayout const& get_descriptor_set_layout() const { return m_descriptor_layout; }
    vk::PipelineLayout const& get_layout() const { return m_pipeline_layout; }
    vk::Pipeline const& get_pipeline() const { return m_pipeline; }

    bool is_valid() const override { return bool(m_pipeline); }
    uint64_t get_push_descriptor_binding_mask() const override { return m_push_binding_mask; }

    virtual vk::PipelineBindPoint get_bind_point() const = 0;

    // Creates the layouts, then the pipeline. If the pipeline can't be built (e.g. missing SPIR-V) the
    // layouts still exist and m_pipeline stays null, so a later recreate() can fix it.
    void create(PipelineDesc const& create_info);
    void destroy();

    // Builds a new VkPipeline from create_info and swaps it in; the handle stays the same. With keep_layout
    // the descriptor set and pipeline layouts are kept, so existing bind groups stay valid. The caller makes
    // sure the GPU no longer uses the old pipeline. Returns false, and keeps the old pipeline, on failure.
    bool recreate(PipelineDesc const& create_info, bool keep_layout = false);

protected:
    // Builds the VkPipeline (and its shader modules) against the existing m_pipeline_layout.
    // Returns a null pipeline on failure.
    virtual vk::Pipeline build_pipeline(PipelineDesc const& create_info) = 0;

    vk::PipelineLayout m_pipeline_layout;
    vk::DescriptorSetLayout m_descriptor_layout;
    vk::Pipeline m_pipeline;

private:
    void create_layouts(PipelineDesc const& create_info);

    // Set in create_layouts from the push-descriptor reflection; see get_push_descriptor_binding_mask().
    uint64_t m_push_binding_mask = 0;
};

class VulkanGraphicsPipelineRHI final : public VulkanPipelineRHI
{
public:
    vk::PipelineBindPoint get_bind_point() const override { return vk::PipelineBindPoint::eGraphics; }

protected:
    vk::Pipeline build_pipeline(PipelineDesc const& create_info) override;
};

class VulkanComputePipelineRHI final : public VulkanPipelineRHI
{
public:
    vk::PipelineBindPoint get_bind_point() const override { return vk::PipelineBindPoint::eCompute; }

protected:
    vk::Pipeline build_pipeline(PipelineDesc const& create_info) override;
};

// Question: do we pack VkImage and VkImageView in 1 class here?
class VulkanImageRHI final : public IRHIImage
{
public:
    ~VulkanImageRHI() override
    {
        destroy();
    }

    void create(ImageDesc const& create_info);

    void destroy();

    void set_from_swapchain(vk::Image image, vk::ImageView view)
    {
        m_image = image;
        m_view = view;
        m_is_swapchain_image = true;
    }

    // private
    vk::Image const& get_image() const { return m_image; }
    vk::ImageView const& get_view() const { return m_view; }
    // View used for storage writes: the 2D-array view for cube images, the normal view otherwise.
    vk::ImageView const& get_storage_view() const { return m_array_view ? m_array_view : m_view; }
    // Descriptor info for binding this image as `type` (CombinedImageSampler, SampledImage or StorageImage).
    vk::DescriptorImageInfo get_descriptor_info(BindGroupType type) const;
    // View create info for descriptor heap writes, which take view create infos instead of views.
    // StorageImage gets the 2D-array view for cube images, like get_storage_view().
    vk::ImageViewCreateInfo const& get_view_create_info(BindGroupType type) const;

    uint32_t get_width() const override { return m_create_info.width; }
    uint32_t get_height() const override { return m_create_info.height; }
    uint32_t get_depth() const override { return m_create_info.depth; }
    gfx::ColorFormat get_format() const override { return m_create_info.format; }
    uint32_t get_mip_levels() const override { return m_create_info.mip_levels; }
    uint32_t get_array_layers() const override { return m_create_info.type == ImageType::Cube ? 6 : m_create_info.array_layers; }
    uint32_t get_sample_count() const override { return m_create_info.sample_count; }

    // View of a sub-range of mips / array layers, created on first use and cached until the image is destroyed.
    // One layer gives a 2D view, several (or force_array) a 2D-array view. Swapchain images return their only view.
    vk::ImageView get_subresource_view(uint32_t base_mip, uint32_t mip_count, uint32_t base_layer, uint32_t layer_count, bool force_array = false);


private:
    bool m_is_swapchain_image = false;

    ImageDesc m_create_info;
    vk::Format m_format;

    vk::Image m_image;
    vk::ImageView m_view;
    // Cube images only: 6-layer 2D-array view over the same image (m_view is the cube view).
    vk::ImageView m_array_view;
    // Create infos of the views above, kept for descriptor heap writes. Empty for swapchain images.
    vk::ImageViewCreateInfo m_view_ci;
    vk::ImageViewCreateInfo m_array_view_ci;
    VmaAllocation m_allocation = nullptr;

    // Cache of get_subresource_view(), keyed by (base_mip, mip_count, base_layer, layer_count, force_array).
    std::mutex m_subresource_view_mutex;
    std::map<std::array<uint32_t, 5>, vk::ImageView> m_subresource_views;

    // #HACK to let swapchain code update internal create info
    friend class VulkanSwapchainRHI;
};

class VulkanTimestampPoolRHI final : public IRHITimestampPool
{
public:
    ~VulkanTimestampPoolRHI() override;

    void create(uint32_t count);

    uint32_t get_count() const override { return m_count; }
    vk::QueryPool get() const { return m_pool; }

private:
    vk::QueryPool m_pool;
    uint32_t m_count = 0;
};

class VulkanBufferRHI final : public IRHIBuffer
{
public:
    // Releases the buffer and its VMA allocation if RHI::destroy() was not called.
    ~VulkanBufferRHI() override { release(); }

    // Frees the buffer and its allocation; safe to call more than once. Does nothing if the RHI is already gone.
    void release();

    [[nodiscard]] uint8_t* get_mapped_ptr() const { return static_cast<uint8_t*>(m_mapped_ptr); }
    [[nodiscard]] vk::Buffer get_buffer() const { return m_buffer; }

    [[nodiscard]] vk::DescriptorBufferInfo const& get_descriptor_info() const { return m_descriptor; }

private:
    vk::Buffer m_buffer;
    vk::DescriptorBufferInfo m_descriptor;
    vk::DeviceSize m_size = 0;
    vk::BufferUsageFlags m_usage_flags;

    VmaAllocation m_allocation = nullptr;
    VkMemoryAllocateFlags m_alloc_flags = 0;

    void* m_mapped_ptr = nullptr;

    friend class VulkanRHI;
};


/**
 * @class VulkanRHI
 * @brief Vulkan backend implementation of the RHI interface.
 *
 * Responsibilities:
 * - Owns Vulkan instance, selected physical device, logical device, queues and the VMA allocator.
 * - Provides low-level, frame-agnostic helpers for resource creation and management:
 *   buffers, images, pipelines, descriptor pools/sets, command buffers and queue submission/present.
 * - Manages device-level lifetime and exposes device/allocator/queue handles for higher layers.
 * - Swapchain/window-specific objects are handled by `VulkanSwapchainRHI` (one swapchain per window).
 *
 * Important constraints / design decisions:
 * - Frame-agnostic: this class does NOT track or manage per-frame lifecycle (no begin_frame/end_frame).
 *   Per-frame descriptor pools, transient allocators and any frame-scoped resources must be owned
 *   and rotated by a higher-level FrameResources / FrameContext in the renderer.
 * - Prefer persistent device-level resources; allocate per-frame descriptor sets from pools controlled
 *   by the renderer when per-frame bindings are required.
 * - Not internally synchronized; callers must ensure proper synchronization for multi-threaded use.
 */
class VulkanRHI final : public RHI
{
public:
    VulkanRHI() = default;
    ~VulkanRHI() override = default;

    // #TODO: Remove this and rely on platform RHI interface
    static VulkanRHI* get();

    void initialize(NativeWindow& main_window) override;
    void deinitialize() override;

    ColorFormat get_supported_depth_format(ArrayProxy<ColorFormat> candidates) const override;

    DeviceProperties const& get_device_properties() const override { return m_device_properties; }
    DeviceFeatures const& get_device_features() const override { return m_device_features; }

    SubmitHandle submit(CommandBufferHandle command_buffer, SwapchainHandle swapchain = nullptr) override;
    void recreate_swapchain(SwapchainHandle const& handle) override;

    void wait_idle() override;
    bool is_ready(SubmitHandle handle) const override;
    void wait(SubmitHandle handle) override;

    // Creation & Destruction
    SwapchainHandle create_swapchain(SwapchainDesc const& create_info) override;
    ImageHandle     create_image(ImageDesc const& create_info) override;
    BufferHandle    create_buffer(BufferDesc const& create_info) override;
    BindGroupHandle create_bind_group(BindGroupCreateInfo const& create_info) override;
    SamplerHandle   create_sampler(SamplerDesc const& create_info) override;
    TimestampPoolHandle create_timestamp_pool(uint32_t count) override;
    bool get_timestamp_results(TimestampPoolHandle const& pool, uint32_t first, uint32_t count, std::span<uint64_t> results) override;
    double get_timestamp_period_ns() const override;
    PipelineHandle  create_pipeline(PipelineDesc const& create_info) override;
    bool            recreate_pipeline(PipelineHandle const& pipeline, PipelineDesc const& desc) override;

    void update_bind_group(BindGroupHandle const& bind_group, uint32_t dst_binding, std::vector<BindGroupBinding> bindings) override;
    void write_resource_descriptors(ArrayProxy<ResourceDescriptorWrite> writes) override;

    // Buffer functions
    void upload(BufferHandle const& buffer, uint64_t offset, uint64_t size, const void* data) override;
    void* get_mapped_ptr(BufferHandle const& buffer) override;
    void* map(BufferHandle const& buffer) override;
    void unmap(BufferHandle const& buffer) override;
    void flush_mapped_memory(BufferHandle const& buffer, size_t offset, size_t size) override;
    void invalidate_mapped_memory(BufferHandle const& buffer, size_t offset, size_t size) override;

    // Image functions
    void upload(ImageHandle const& image, ImageSubresourceRange const& range, const void* data, uint64_t size) override;

    CommandBufferHandle acquire_command_buffer() override;

    void destroy(SwapchainHandle const& handle) override;
    void destroy(SamplerHandle const& sampler) override;
    void destroy(BufferHandle const& buffer) override;
    void destroy(ImageHandle const& image) override;
    void destroy(BindGroupHandle const& bind_group) override;
    void destroy(PipelineHandle const& handle) override;

    // --------------------
    // private API
    // --------------------
    vk::Instance       get_instance() const { return m_instance; }
    vk::PhysicalDevice get_physical_device() const { return m_physical_device; }
    vk::Device         get_device() const { return m_device; }
    vk::SurfaceKHR     get_surface() const { return m_surface; }

    VmaAllocator       get_allocator() const { return m_allocator; }

    vk::DescriptorPool get_global_descriptor_pool() const { return m_global_descriptor_pool; }

    vk::Sampler get_linear_sampler() const;

    template<typename T>
    void set_debug_name(T const& handle, std::string_view name) const;

    uint64_t get_gpu_address(BufferHandle const& buffer) const override;

private:
    mutable vk::Sampler m_global_linear_sampler;

    PipelineHandle create_compute(PipelineDesc const& desc);
    PipelineHandle create_graphics(PipelineDesc const& desc);

    void setup_debug_messenger();
    void pick_physical_device();
    void setup_device();
    void query_device_properties();
    void setup_allocator();

    static VkBool32 debug_callback(vk::DebugUtilsMessageSeverityFlagBitsEXT message_severity,
        vk::DebugUtilsMessageTypeFlagsEXT message_type,
        vk::DebugUtilsMessengerCallbackDataEXT const* callback_data,
        void* user_data);

    vk::Instance m_instance = nullptr;
    vk::PhysicalDevice m_physical_device = nullptr;
    vk::Device m_device = nullptr;
    vk::DebugUtilsMessengerEXT m_debug_messenger = nullptr;
    vk::SurfaceKHR m_surface = nullptr;

    DeviceProperties m_device_properties;
    DeviceFeatures m_device_features;

    // Optional device extensions. has_* is set when the selected device supports the extension;
    // *_chained is set when its feature struct was added to the device create info (only if has_*).
    bool m_has_descriptor_heap = false;
    bool m_has_untyped_pointers = false;
    bool m_descriptor_heap_chained = false;
    bool m_untyped_pointers_chained = false;

    vk::Queue m_gfx_queue;
    vk::Queue m_present_queue;

    vk::DescriptorPool m_global_descriptor_pool;
    vk::CommandPool m_command_pool;

    VmaAllocator m_allocator = nullptr;

    static constexpr uint32_t MaxCommandBuffers = 64;
public:
    struct CommandBufferInfo
    {
        uint32_t idx = -1;
        vk::CommandBuffer buffer;
        vk::CommandBuffer allocated;

        SubmitHandle submit_handle;
        vk::Fence fence;         // Fence to track when the submit is finished for this command buffer.
        vk::Semaphore semaphore; // Semaphore to track when this command buffer is finished executing

        bool is_recording = false;
    };
    CommandBufferInfo const& internal_acquire_command_buffer();

private:
    std::shared_ptr<ICommandBuffer> m_current_command_buffer;
    SubmitHandle m_last_submit_handle{};

    uint64_t m_submit_counter = 1; // 0 is reserved for an empty SubmitHandle
    uint32_t m_num_available_buffers = MaxCommandBuffers;
    std::array<CommandBufferInfo, MaxCommandBuffers> m_command_buffers;
};

template<typename T, typename HandleType>
inline T* cast_to(HandleType const& handle)
{
    return std::static_pointer_cast<T>(handle).get();
}

// Logs every semaphore/fence/image used per frame to debug synchronization.
#ifndef GFX_LOG_SYNC
#define GFX_LOG_SYNC 0
#endif

// Raw handle value for logging, matches the handles shown in validation messages.
template<typename T>
inline uint64_t vk_handle_value(T const& handle)
{
    return reinterpret_cast<uint64_t>((typename T::NativeType)handle);
}

template<typename T>
void VulkanRHI::set_debug_name(T const& handle, std::string_view name) const
{
    std::string const name_str(name);
    vk::DebugUtilsObjectNameInfoEXT name_info{
        .objectType = VulkanRHIObjectTraits<T>::object_type,
        .objectHandle = vk_handle_value(handle),
        .pObjectName = name_str.c_str(),
    };
    chk(m_device.setDebugUtilsObjectNameEXT(name_info));
}

} // namespace gfx
