#include "rhi.pch.h"
#include "vk_swapchain.h"

#include <SDL.h>
#include <SDL_vulkan.h>
#include "vk_rhi.h"

#include "rhi_core/core_log.h"
#include "rhi_core/core_assert.h"

namespace gfx
{


void VulkanSwapchainRHI::create(SwapchainDesc const& create_info)
{
	m_create_info = create_info;
	m_window = create_info.window;

	// Per-slot sync objects don't depend on the swapchain images, so they live for the swapchain's lifetime.
	auto rhi = VulkanRHI::get();
	vk::Device device = rhi->get_device();
	for (uint32_t i = 0; i < m_frame_sync.size(); ++i)
	{
		FrameSync& sync = m_frame_sync[i];
		sync.acquire = chk(device.createSemaphore({}));
		sync.render_finished = chk(device.createSemaphore({}));
		sync.present_fence = chk(device.createFence({}));
		rhi->set_debug_name(sync.acquire, std::format("Swapchain - Acquire Semaphore {}", i));
		rhi->set_debug_name(sync.render_finished, std::format("Swapchain - Render Finished Semaphore {}", i));
		rhi->set_debug_name(sync.present_fence, std::format("Swapchain - Present Fence {}", i));
	}

	recreate();
}

void VulkanSwapchainRHI::wait_pending_presents()
{
	vk::Device device = VulkanRHI::get()->get_device();
	for (FrameSync& sync : m_frame_sync)
	{
		if (!sync.present_pending)
			continue;
		chk(device.waitForFences({ sync.present_fence }, true, UINT64_MAX));
		chk(device.resetFences({ sync.present_fence }));
		sync.present_pending = false;
	}
}

void VulkanSwapchainRHI::recreate()
{
#if 1
	m_needs_update = false;

	// #TODO: Do we want to support being able to create a swapchain for another window?
	auto physical_device = VulkanRHI::get()->get_physical_device();
	auto device = VulkanRHI::get()->get_device();
	auto instance = VulkanRHI::get()->get_instance();

	// Assert that the window is the same, if the recreation function is called with a different window something has really gone wrong.  
	assert(m_create_info.window == m_window);

	// Create the surface
	if (m_create_info.window)
	{
		if (m_surface)
		{
			instance.destroySurfaceKHR(m_surface);
		}

		VkSurfaceKHR surface = nullptr;
		chk(SDL_Vulkan_CreateSurface(static_cast<SDL_Window*>(m_create_info.window->sdl_window), static_cast<VkInstance>(instance), &surface) == SDL_TRUE);
		m_surface = surface;
	}
	else
	{
		m_surface = VulkanRHI::get()->get_surface();
	}


	vk::SwapchainKHR old_chain = m_swapchain;

	// vkDeviceWaitIdle doesn't cover the presentation engine: wait for the queued presents before the old
	// swapchain's images and views go away.
	wait_pending_presents();

	for (size_t i = 0; i < m_views.size(); ++i)
	{
		vkDestroyImageView(device, m_views[i], nullptr);
	}

	m_rhi_images.clear();

	auto formats = *physical_device.getSurfaceFormatsKHR(m_surface);

	const ColorFormat imageFormat{ m_create_info.color_format };
	assert(std::find_if(formats.begin(), formats.end(), [imageFormat](vk::SurfaceFormatKHR surface_fmt) {return surface_fmt.format == rhi_flag_convert<vk::Format>(imageFormat); }) != formats.end());

	m_format = imageFormat;

	VkSurfaceCapabilitiesKHR surfaceCaps{};
	vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device, m_surface, &surfaceCaps);

	uint32_t preferredImageCount = 3;
	uint32_t imageCount = std::max(std::min(preferredImageCount, surfaceCaps.maxImageCount), surfaceCaps.minImageCount);
	vk::SwapchainCreateInfoKHR swapchainCI{
		.surface = m_surface,
		.minImageCount = imageCount,
		.imageFormat = rhi_flag_convert<vk::Format>(imageFormat),
		.imageColorSpace = vk::ColorSpaceKHR::eSrgbNonlinear,
		.imageExtent {.width = surfaceCaps.currentExtent.width, .height = surfaceCaps.currentExtent.height },
		.imageArrayLayers = 1,
		.imageUsage = vk::ImageUsageFlagBits::eColorAttachment,
		.imageSharingMode = vk::SharingMode::eExclusive,
		.queueFamilyIndexCount = 0,
		.pQueueFamilyIndices = nullptr,
		.preTransform = vk::SurfaceTransformFlagBitsKHR::eIdentity,
		.compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque,
		.presentMode = m_create_info.enable_vsync ? vk::PresentModeKHR::eFifo : vk::PresentModeKHR::eImmediate,
		.clipped = VK_TRUE,
		.oldSwapchain = old_chain
	};
	m_width = swapchainCI.imageExtent.width;
	m_height = swapchainCI.imageExtent.height;
	Log::verbose(LogCategory::Renderer, "creating swapchain.");

	auto result = device.createSwapchainKHR(swapchainCI);
	chk(result.result);

	if (result.has_value())
	{
		m_swapchain = result.value;
	}
	Log::info(LogCategory::Renderer, "Swapchain created ({}x{})", surfaceCaps.currentExtent.width, surfaceCaps.currentExtent.height);

	auto images = device.getSwapchainImagesKHR(m_swapchain);
	chk(images);

	m_images = images.value;
	m_views.resize(m_images.size());
	for (uint32_t i = 0; i < m_images.size(); ++i)
	{
		m_rhi_images.push_back(std::make_shared<VulkanImageRHI>());
		auto image = m_rhi_images.back();
		vk::ImageViewCreateInfo view_ci{
			.image = m_images[i],
			.viewType = vk::ImageViewType::e2D,
			.format = rhi_flag_convert<vk::Format>(imageFormat),
			.subresourceRange = {
				.aspectMask = vk::ImageAspectFlagBits::eColor, .levelCount = 1, .layerCount = 1
			}
		};
		m_views[i] = *device.createImageView(view_ci);
        auto image_rhi = cast_to<VulkanImageRHI>(image);
		image_rhi->set_from_swapchain(m_images[i], m_views[i]);
		image_rhi->m_create_info.width = m_width;
		image_rhi->m_create_info.height = m_height;
		image_rhi->m_create_info.depth = 1;
		image_rhi->m_create_info.format = m_format;
	}

	if (old_chain)
	{
		device.destroySwapchainKHR(old_chain);
	}
#endif
}

void VulkanSwapchainRHI::destroy()
{
	if (m_swapchain)
	{
		auto device = VulkanRHI::get()->get_device();
		wait_pending_presents();

		for (const auto& view : m_views)
		{
			device.destroyImageView(view);
		}

		for (FrameSync& sync : m_frame_sync)
		{
			device.destroySemaphore(sync.acquire);
			device.destroySemaphore(sync.render_finished);
			device.destroyFence(sync.present_fence);
			sync = {};
		}

		device.destroySwapchainKHR(m_swapchain);
	}

	if (m_create_info.window)
	{
		auto instance = VulkanRHI::get()->get_instance();
		instance.destroySurfaceKHR(m_surface);
	}
}

int32_t VulkanSwapchainRHI::acquire_next_image(VkSemaphore present_semaphore, bool& update_chain)
{
	auto device = VulkanRHI::get()->get_device();

	uint32_t imageIndex = 0;
	VkResult result = vkAcquireNextImageKHR(device, m_swapchain, UINT64_MAX, present_semaphore, VK_NULL_HANDLE, &imageIndex);
	if (result != VK_SUCCESS)
	{
		if (result == VK_ERROR_OUT_OF_DATE_KHR)
		{
			update_chain = true;
		}
		else
		{
			chk(result);
		}
	}
	return imageIndex;
}

int32_t VulkanSwapchainRHI::begin_frame()
{
	// Wait for the present queued g_maxFramesInFlight frames ago (the last user of this slot), not the previous
	// frame's, so the CPU can run up to g_maxFramesInFlight frames ahead. Once its fence signals, this slot's
	// acquire and render-finished semaphores are no longer in use and can be reused.
	vk::Device device = VulkanRHI::get()->get_device();
	FrameSync& sync = current_frame_sync();
	if (sync.present_pending)
	{
#if GFX_LOG_SYNC
		Log::verbose(LogCategory::RHI, "[sync] begin_frame: wait present fence {:#x} (slot {})", vk_handle_value(sync.present_fence), m_frame_index);
#endif
		chk(device.waitForFences({ sync.present_fence }, true, UINT64_MAX));
		chk(device.resetFences({ sync.present_fence }));
		sync.present_pending = false;
	}

	vk::Semaphore present_semaphore = sync.acquire;

	// Cache the acquire semaphore so we know what we have to wait for when submitting a command list.
#if GFX_LOG_SYNC
	uint32_t prev_image = m_current_image;
#endif
	m_current_image = acquire_next_image(present_semaphore, m_needs_update);
	m_prev_acquire_semaphore = present_semaphore;

#if GFX_LOG_SYNC
	Log::verbose(LogCategory::RHI, "[sync] begin_frame: frame {} | acquire signals sem {:#x} (slot of image {}) -> image {} | needs_update={}",
		m_frame_index, vk_handle_value(present_semaphore), prev_image, m_current_image, m_needs_update);
#endif

	return m_current_image;
}

void VulkanSwapchainRHI::end_frame()
{
	m_frame_index = (m_frame_index + 1) % g_maxFramesInFlight;
}

}
