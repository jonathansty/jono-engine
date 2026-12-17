#include "rhi.pch.h"
#include "vk_rhi.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>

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

VulkanRHI* VulkanRHI::get()
{
    return static_cast<VulkanRHI*>(RHI::get());
}

void VulkanRHI::initialize(NativeWindow& main_window)
{
    VULKAN_HPP_DEFAULT_DISPATCHER.init();

    vk::ApplicationInfo app_info = vk::ApplicationInfo()
        .setPApplicationName("HOW TO VULKAN")
        .setApiVersion(VK_API_VERSION_1_4);

    std::vector<const char*> instance_extensions;
    if (main_window.sdl_window)
    {
        SDL_Window* sdl_window = static_cast<SDL_Window*>(main_window.sdl_window);
        unsigned int sdl_extension_count = 0;
        SDL_Vulkan_GetInstanceExtensions(sdl_window, &sdl_extension_count, nullptr);
        instance_extensions.resize(sdl_extension_count);
        SDL_Vulkan_GetInstanceExtensions(sdl_window, &sdl_extension_count, instance_extensions.data());
    }
    instance_extensions.push_back(VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
    instance_extensions.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
    // Debug utils is needed in every build: the debug messenger, object names and debug labels are always used.
    instance_extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    std::vector<const char*> instance_layers;
#if _DEBUG
    instance_layers.push_back("VK_LAYER_KHRONOS_validation");
#endif

    vk::InstanceCreateInfo instance_ci = vk::InstanceCreateInfo()
        .setPApplicationInfo(&app_info)
        .setEnabledLayerCount(instance_layers.size())
        .setPpEnabledLayerNames(instance_layers.data())
        .setEnabledExtensionCount(instance_extensions.size())
        .setPpEnabledExtensionNames(instance_extensions.data());

    vk::Result result = vk::createInstance(&instance_ci, nullptr, &m_instance);
    chk(result);

    VULKAN_HPP_DEFAULT_DISPATCHER.init(m_instance);

    setup_debug_messenger();

    // Create the main surface
    VkSurfaceKHR surface;
    chk(SDL_Vulkan_CreateSurface(static_cast<SDL_Window*>(main_window.sdl_window), static_cast<VkInstance>(m_instance), &surface) == SDL_TRUE);
    m_surface = surface;

    pick_physical_device();
    setup_device();
    query_device_properties();

    setup_allocator();

    // #TODO: Temporary until better management strategy
    std::array<vk::DescriptorPoolSize, 6> pool_sizes = {
        vk::DescriptorPoolSize{
            .type = vk::DescriptorType::eStorageImage,
            .descriptorCount = 64
        },
        vk::DescriptorPoolSize{
            .type = vk::DescriptorType::eSampledImage,
            .descriptorCount = 1024
        },
        vk::DescriptorPoolSize{
            .type = vk::DescriptorType::eSampler,
            .descriptorCount = 64
        },
        vk::DescriptorPoolSize{
            .type = vk::DescriptorType::eUniformBuffer,
            .descriptorCount = 1024
        },
        vk::DescriptorPoolSize{
            .type = vk::DescriptorType::eStorageBuffer,
            .descriptorCount = 1024
        },
        vk::DescriptorPoolSize{
            .type = vk::DescriptorType::eCombinedImageSampler,
            .descriptorCount = 1024
        }
    };

    // #TODO: Come up with a way to configure this better.
    vk::DescriptorPoolCreateInfo pool_ci{
        .flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
        .maxSets = 1024,
        .poolSizeCount = pool_sizes.size(),
        .pPoolSizes = pool_sizes.data()
    };
    m_global_descriptor_pool = chk(m_device.createDescriptorPool(pool_ci));

    m_command_pool = chk(m_device.createCommandPool(vk::CommandPoolCreateInfo{
        .flags = vk::CommandPoolCreateFlagBits::eResetCommandBuffer | vk::CommandPoolCreateFlagBits::eTransient,
        .queueFamilyIndex = 0, // #TODO: we need to find the proper queue family index here instead of hardcoding it
    }));

    auto command_buffers = chk(m_device.allocateCommandBuffers(vk::CommandBufferAllocateInfo{
        .commandPool = m_command_pool,
        .level = vk::CommandBufferLevel::ePrimary,
        .commandBufferCount = MaxCommandBuffers
    }));

    for (uint32_t i = 0; i < MaxCommandBuffers; i++)
    {
        m_command_buffers[i] = CommandBufferInfo();
        m_command_buffers[i].allocated = command_buffers[i];

        m_command_buffers[i].semaphore = chk(m_device.createSemaphore({}));
        m_command_buffers[i].fence = chk(m_device.createFence({}));
        m_command_buffers[i].idx = i;
        m_command_buffers[i].submit_handle.buffer_idx = i;

        set_debug_name(m_command_buffers[i].allocated, std::format("CommandBuffer {}", i));
        set_debug_name(m_command_buffers[i].semaphore, std::format("CommandBuffer {} - Semaphore", i));
        set_debug_name(m_command_buffers[i].fence, std::format("CommandBuffer {} - Fence", i));
    }
}

void VulkanRHI::deinitialize()
{
    if (m_global_linear_sampler)
    {
        m_device.destroySampler(m_global_linear_sampler);
    }

    m_device.destroyDescriptorPool(m_global_descriptor_pool);

    // Freeing the pool frees the command buffers, but not their semaphores and fences.
    for (auto& cb : m_command_buffers)
    {
        m_device.destroySemaphore(cb.semaphore);
        m_device.destroyFence(cb.fence);
    }
    m_device.destroyCommandPool(m_command_pool);

    vmaDestroyAllocator(m_allocator);

    m_device.destroy();

    m_instance.destroySurfaceKHR(m_surface);
    m_instance.destroyDebugUtilsMessengerEXT(m_debug_messenger);

    m_instance.destroy();
}

ColorFormat VulkanRHI::get_supported_depth_format(ArrayProxy<ColorFormat> formats) const
{
    for (ColorFormat const& format : formats)
    {
        vk::Format vk_format = rhi_flag_convert<vk::Format>(format);
        auto properties = m_physical_device.getFormatProperties2(vk_format);
        if (properties.formatProperties.optimalTilingFeatures & vk::FormatFeatureFlagBits::eDepthStencilAttachment)
        {
            return format;
        }
    }
    return ColorFormat::Undefined;
}

VkBool32 VulkanRHI::debug_callback(vk::DebugUtilsMessageSeverityFlagBitsEXT message_severity,
    vk::DebugUtilsMessageTypeFlagsEXT message_type,
    vk::DebugUtilsMessengerCallbackDataEXT const* callback_data,
    void* user_data)
{
    LogLevel level = LogLevel::Info;
    char const* severity_name = "info";
    if (message_severity & vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
    {
        level = LogLevel::Error;
        severity_name = "error";
    }
    else if (message_severity & vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning)
    {
        level = LogLevel::Warning;
        severity_name = "warning";
    }

    // Warnings and errors also go straight to stderr, so validation problems show up even if logging is not set up
    // and fail Tools/BootTest.cmd (which requires an empty stderr). Info/verbose stay in the logger only.
    if (level == LogLevel::Warning || level == LogLevel::Error)
    {
        std::fprintf(stderr, "[validation %s] %s\n", severity_name, callback_data->pMessage);
    }
    Log::detail::write(level, LogCategory::RHI, "validation layer: {}", callback_data->pMessage);
    return VK_FALSE;
}

void VulkanRHI::setup_debug_messenger()
{
    vk::DebugUtilsMessengerCreateInfoEXT create_info{
        .flags = {},
        .messageSeverity =  vk::DebugUtilsMessageSeverityFlagBitsEXT::eError | vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning | vk::DebugUtilsMessageSeverityFlagBitsEXT::eInfo,
        .messageType = vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral | vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
        .pfnUserCallback = VulkanRHI::debug_callback,
        .pUserData = this
    };
    chk(m_instance.createDebugUtilsMessengerEXT(&create_info, nullptr, &m_debug_messenger));
}

namespace
{
    bool has_extension(std::vector<vk::ExtensionProperties> const& available, char const* name)
    {
        return std::any_of(available.begin(), available.end(), [name](vk::ExtensionProperties const& extension)
        {
            return std::string_view(extension.extensionName) == name;
        });
    }
}

void VulkanRHI::pick_physical_device()
{
    vk::ResultValue<std::vector<vk::PhysicalDevice>> result_value = m_instance.enumeratePhysicalDevices();
    chk(result_value.result);

    auto& devices = result_value.value;
    Log::info(LogCategory::RHI, "Found {} devices.", devices.size());

    // Needed on every device. The descriptor heap and untyped pointer extensions are optional and checked below.
    constexpr std::array<char const*, 4> required_extensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME,
        VK_KHR_SHADER_DRAW_PARAMETERS_EXTENSION_NAME,
        VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME,
    };

    // A device is usable with Vulkan 1.4 (the feature chain relies on it), the required extensions, and a
    // graphics queue family that can present to our surface.
    auto is_suitable = [this, &required_extensions](vk::PhysicalDevice device) -> bool
    {
        if (device.getProperties().apiVersion < VK_API_VERSION_1_4)
        {
            return false;
        }

        auto extensions_result = device.enumerateDeviceExtensionProperties();
        chk(extensions_result.result);
        for (char const* name : required_extensions)
        {
            if (!has_extension(extensions_result.value, name))
            {
                return false;
            }
        }

        std::vector<vk::QueueFamilyProperties> families = device.getQueueFamilyProperties();
        for (uint32_t family_idx = 0; family_idx < families.size(); ++family_idx)
        {
            if (!(families[family_idx].queueFlags & vk::QueueFlagBits::eGraphics))
            {
                continue;
            }
            auto present_supported = device.getSurfaceSupportKHR(family_idx, m_surface);
            if (present_supported.result == vk::Result::eSuccess && present_supported.value)
            {
                return true;
            }
        }
        return false;
    };

    // Prefer the first suitable discrete GPU, otherwise the first suitable GPU of any other type.
    std::optional<vk::PhysicalDevice> discrete;
    std::optional<vk::PhysicalDevice> other;
    for (vk::PhysicalDevice const& device : devices)
    {
        vk::PhysicalDeviceProperties properties = device.getProperties();
        if (!is_suitable(device))
        {
            Log::info(LogCategory::RHI, "Skipping GPU '{}': missing Vulkan 1.4, required extensions or a present queue", std::string_view(properties.deviceName));
            continue;
        }

        if (properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu)
        {
            if (!discrete.has_value())
            {
                discrete = device;
            }
        }
        else if (!other.has_value())
        {
            other = device;
        }
    }

    std::optional<vk::PhysicalDevice> chosen = discrete.has_value() ? discrete : other;
    if (!chosen.has_value())
    {
        Log::error(LogCategory::RHI, "No suitable GPU found (needs Vulkan 1.4, a present queue and the required extensions).");
        chk(false);
        return;
    }
    m_physical_device = *chosen;

    vk::PhysicalDeviceProperties chosen_properties = m_physical_device.getProperties();
    Log::info(LogCategory::RHI, "Selected GPU: {} ({})", std::string_view(chosen_properties.deviceName),
        chosen_properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu ? "discrete" : "not discrete, no discrete GPU suitable");

    // Optional extensions: only enabled (and chained) when the selected device has them.
    auto extensions_result = m_physical_device.enumerateDeviceExtensionProperties();
    chk(extensions_result.result);
    m_has_descriptor_heap = has_extension(extensions_result.value, VK_EXT_DESCRIPTOR_HEAP_EXTENSION_NAME);
    m_has_untyped_pointers = has_extension(extensions_result.value, VK_KHR_SHADER_UNTYPED_POINTERS_EXTENSION_NAME);
    Log::info(LogCategory::RHI, "Optional extensions: descriptor heap {}, untyped pointers {}",
        m_has_descriptor_heap ? "yes" : "no", m_has_untyped_pointers ? "yes" : "no");
    if (!m_has_descriptor_heap)
    {
        Log::warning(LogCategory::RHI, "VK_EXT_descriptor_heap is not supported by this GPU");
    }
}

void VulkanRHI::setup_device()
{
    Log::info(LogCategory::RHI, "Using device: {}", std::string_view(m_physical_device.getProperties().deviceName));

    // 1. Determine queue families (graphics, present)
    std::optional<uint32_t> gfx_queue_family = {};
    std::optional<uint32_t> present_queue_family = {};
    uint32_t gfx_queue_index = 0;
    uint32_t present_queue_index = 0;

    std::vector<vk::QueueFamilyProperties> queue_families = m_physical_device.getQueueFamilyProperties();

    // #TODO: Queue family picking for present here might be too early. This might have to be done in the swapchain. We just need to ensure our device creation is flexible enough so we have the available queues created *just* in case.
    for (int32_t queue_family_idx = 0; queue_family_idx < queue_families.size(); ++queue_family_idx)
    {
        vk::QueueFamilyProperties const& properties = queue_families[queue_family_idx];
        if (properties.queueFlags & vk::QueueFlagBits::eGraphics)
        {
            if (!gfx_queue_family.has_value())
            {
                gfx_queue_family = queue_family_idx;
            }
        }

        auto is_present_supported = m_physical_device.getSurfaceSupportKHR(queue_family_idx, m_surface);
        chk(is_present_supported.result);
        if (is_present_supported.has_value() && is_present_supported.value)
        {
            present_queue_family = queue_family_idx;
        }

        if (gfx_queue_family.has_value() && present_queue_family.has_value())
            break;
    }
    Log::info(LogCategory::RHI, "Queue families:");
    Log::info(LogCategory::RHI, "\tGFX: {}", *gfx_queue_family);
    Log::info(LogCategory::RHI, "\tPRESENT: {}", *present_queue_family);
    assert(*gfx_queue_family == *present_queue_family);

    std::array<float, 2> const priorities{ 1.0f, 1.0f };
    std::vector<vk::DeviceQueueCreateInfo> queue_ci{};

    if (present_queue_family == gfx_queue_family)
    {
        gfx_queue_index = 0;
        present_queue_index = 1;
        queue_ci.push_back(
            vk::DeviceQueueCreateInfo{
                .queueFamilyIndex = *present_queue_family,
                .queueCount = 2,
                .pQueuePriorities = priorities.data()
            }
        );
    }
    else
    {
        queue_ci.emplace_back(vk::DeviceQueueCreateInfo{
            .queueFamilyIndex = *gfx_queue_family,
            .queueCount = 1,
            .pQueuePriorities = priorities.data()
        });

        queue_ci.emplace_back(vk::DeviceQueueCreateInfo{
            .queueFamilyIndex = *present_queue_family,
            .queueCount = 1,
            .pQueuePriorities = priorities.data()
        });
    }

    std::vector<const char*> device_extensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME,
        VK_KHR_SHADER_DRAW_PARAMETERS_EXTENSION_NAME, // Necessary for draw parameters in spirv. For some reason pp_resolve triggers this
        VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME, // Necessary for atomic float operations in spirv
    };
    // Optional: only enabled when pick_physical_device found them on the selected GPU.
    if (m_has_descriptor_heap)
    {
        device_extensions.push_back(VK_EXT_DESCRIPTOR_HEAP_EXTENSION_NAME); // Enable descriptor heaps to unlock bindless
    }
    if (m_has_untyped_pointers)
    {
        device_extensions.push_back(VK_KHR_SHADER_UNTYPED_POINTERS_EXTENSION_NAME); // Enable to allow referencing descriptor heap handles with slang
    }
    bool is_nvidia = strstr((const char*)m_physical_device.getProperties().deviceName, "NVIDIA");
    if (is_nvidia)
    {
        device_extensions.push_back(VK_EXT_MEMORY_PRIORITY_EXTENSION_NAME);
        device_extensions.push_back(VK_EXT_PAGEABLE_DEVICE_LOCAL_MEMORY_EXTENSION_NAME);
    }

    // Feature structs. The core ones are always chained. The optional ones are only chained when their extension
    // is enabled, since a feature struct for an extension the device doesn't have is invalid.
    vk::PhysicalDeviceVulkan14Features features_14{
        .pushDescriptor = true, // Core in Vulkan 1.4, used by pushDescriptorSet in vk_command_buffer.cpp.
    };
    vk::PhysicalDeviceVulkan13Features features_13{
        .synchronization2 = true,
        .dynamicRendering = true
    };
    vk::PhysicalDeviceVulkan12Features features_12{
        .descriptorIndexing = true,
        .descriptorBindingVariableDescriptorCount = true,
        .runtimeDescriptorArray = true,
        .timelineSemaphore = true,
        .bufferDeviceAddress = true
    };
    vk::PhysicalDeviceVulkan11Features features_11{
        .shaderDrawParameters = true,
    };
    // PhysicalDeviceFeatures2
    vk::PhysicalDeviceFeatures const supported_features = m_physical_device.getFeatures();
    vk::PhysicalDeviceFeatures2 features_2{
        .features =
        {
            .depthBiasClamp = supported_features.depthBiasClamp,
            .samplerAnisotropy = VK_TRUE,
        }
    };
    vk::PhysicalDeviceSwapchainMaintenance1FeaturesKHR swapchain_maintenance_1{
        .swapchainMaintenance1 = VK_TRUE
    };
    vk::PhysicalDevicePageableDeviceLocalMemoryFeaturesEXT pageable_memory{
        .pageableDeviceLocalMemory = is_nvidia
    };
    vk::PhysicalDeviceShaderAtomicFloatFeaturesEXT atomic_float{
        .shaderBufferFloat32Atomics = true,
        .shaderBufferFloat32AtomicAdd = true,
    };
    vk::PhysicalDeviceDescriptorHeapFeaturesEXT descriptor_heap_features{
        .descriptorHeap = true,
    };
    vk::PhysicalDeviceShaderUntypedPointersFeaturesKHR untyped_pointer_features{
        .shaderUntypedPointers = true,
    };

    vk::DeviceCreateInfo device_ci{
        .queueCreateInfoCount = (uint32_t)queue_ci.size(),
        .pQueueCreateInfos = queue_ci.data(),
        .enabledExtensionCount = static_cast<uint32_t>(device_extensions.size()),
        .ppEnabledExtensionNames = device_extensions.data()
    };

    // Link the pNext chain by hand, because the optional structs come and go. Vulkan doesn't care about the order.
    void* next = nullptr;
    auto link = [&next](auto& feature)
    {
        feature.pNext = next;
        next = &feature;
    };
    link(features_14);
    link(features_13);
    link(features_12);
    link(features_11);
    link(features_2);
    link(swapchain_maintenance_1);
    link(pageable_memory);
    link(atomic_float);
    if (m_has_descriptor_heap)
    {
        link(descriptor_heap_features);
    }
    m_descriptor_heap_chained = m_has_descriptor_heap;
    if (m_has_untyped_pointers)
    {
        link(untyped_pointer_features);
    }
    m_untyped_pointers_chained = m_has_untyped_pointers;
    device_ci.pNext = next;

    auto result = m_physical_device.createDevice(device_ci);
    chk(result.result);
    if (result.has_value())
    {
        m_device = result.value;
    }

    // Remember what was enabled. Optional features count only when their struct was chained.
    m_device_features = DeviceFeatures{
        .descriptor_heap = m_descriptor_heap_chained && bool(descriptor_heap_features.descriptorHeap),
        .sampler_anisotropy = bool(features_2.features.samplerAnisotropy),
        .shader_buffer_float32_atomic_add = bool(atomic_float.shaderBufferFloat32AtomicAdd),
        .pageable_device_local_memory = bool(pageable_memory.pageableDeviceLocalMemory),
    };

    m_gfx_queue = m_device.getQueue(*gfx_queue_family, gfx_queue_index);
    m_present_queue = m_gfx_queue;
}

void VulkanRHI::query_device_properties()
{
    // Descriptor heap properties are only queried when the extension is present. Otherwise they stay zeroed.
    vk::PhysicalDeviceDescriptorHeapPropertiesEXT heap{};
    vk::PhysicalDeviceProperties2 properties2{};
    if (m_has_descriptor_heap)
    {
        properties2.pNext = &heap;
    }
    m_physical_device.getProperties2(&properties2);

    vk::PhysicalDeviceProperties const& props = properties2.properties;

    m_device_properties = DeviceProperties{
        .device_name = std::string(std::string_view(props.deviceName)),
        .vendor_id = props.vendorID,
        .is_discrete = props.deviceType == vk::PhysicalDeviceType::eDiscreteGpu,
        .max_push_constants_size = props.limits.maxPushConstantsSize,
        .max_sampler_anisotropy = props.limits.maxSamplerAnisotropy,
        .min_uniform_buffer_offset_alignment = props.limits.minUniformBufferOffsetAlignment,
        .min_storage_buffer_offset_alignment = props.limits.minStorageBufferOffsetAlignment,
        .descriptor_heap = {
            .resource_heap_alignment = heap.resourceHeapAlignment,
            .sampler_heap_alignment = heap.samplerHeapAlignment,
            .max_resource_heap_size = heap.maxResourceHeapSize,
            .max_sampler_heap_size = heap.maxSamplerHeapSize,
            .min_resource_heap_reserved_range = heap.minResourceHeapReservedRange,
            .min_sampler_heap_reserved_range = heap.minSamplerHeapReservedRange,
            .image_descriptor_size = heap.imageDescriptorSize,
            .buffer_descriptor_size = heap.bufferDescriptorSize,
            .sampler_descriptor_size = heap.samplerDescriptorSize,
            .image_descriptor_alignment = heap.imageDescriptorAlignment,
            .buffer_descriptor_alignment = heap.bufferDescriptorAlignment,
            .sampler_descriptor_alignment = heap.samplerDescriptorAlignment,
            .max_push_data_size = heap.maxPushDataSize,
        },
    };

    if (m_has_descriptor_heap)
    {
        auto const& h = m_device_properties.descriptor_heap;
        Log::info(LogCategory::RHI, "Descriptor heap: image {} B, buffer {} B, sampler {} B, push data {} B",
            h.image_descriptor_size, h.buffer_descriptor_size, h.sampler_descriptor_size, h.max_push_data_size);
        Log::info(LogCategory::RHI, "Descriptor heap reserved: resource {} B, sampler {} B",
            h.min_resource_heap_reserved_range, h.min_sampler_heap_reserved_range);
    }
}

void VulkanRHI::setup_allocator()
{
    VmaVulkanFunctions vk_functions{
        .vkGetInstanceProcAddr = vkGetInstanceProcAddr,
        .vkGetDeviceProcAddr = vkGetDeviceProcAddr,
        .vkCreateImage = vkCreateImage
    };
    VmaAllocatorCreateInfo allocator_ci{
        .flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
        .physicalDevice = m_physical_device,
        .device = m_device,
        .pVulkanFunctions = &vk_functions,
        .instance = m_instance
    };
    chk(vmaCreateAllocator(&allocator_ci, &m_allocator));
}

} // namespace gfx
