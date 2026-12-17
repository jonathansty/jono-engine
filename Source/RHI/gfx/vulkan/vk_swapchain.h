#pragma once

#include "gfx/rhi.h"

namespace gfx
{

class VulkanSwapchainRHI final : public IRHISwapchain
{
public:

	VulkanSwapchainRHI() {};
	virtual ~VulkanSwapchainRHI() {}

	void create(SwapchainDesc const& create_info);
	void recreate();
	void destroy();

	ColorFormat get_color_format() const override { return m_format; }

	vk::ImageView get_image_view(uint32_t idx) const { return m_views[idx]; }
	vk::Image     get_image(uint32_t idx) const { return m_images[idx]; }

	ImageHandle const& get_rhi_image() const override { return m_rhi_images[m_current_image]; }

	const ColorFormat& get_format() const { return m_format; }

	int32_t acquire_next_image(VkSemaphore present_semaphore, bool& update_chain);
	int32_t begin_frame() override;
	void end_frame();

	bool requires_update() const override { return m_needs_update; }

	const vk::SwapchainKHR& get_raw() const { return m_swapchain; }
	uint32_t get_image_count() const override { return m_images.size(); }

	uint32_t get_width() const override { return m_width; }
	uint32_t get_height() const override { return m_height; }


	const uint32_t& get_current_image_index() const { return m_current_image; }
	const vk::Image& get_current_image() const { return m_images[m_current_image]; }
	const vk::ImageView& get_current_view() const { return m_views[m_current_image]; }

private:

	bool m_needs_update = false;
	uint32_t m_current_image = 0;
	vk::SwapchainKHR m_swapchain;

	ColorFormat m_format = ColorFormat::Undefined;

	std::vector<ImageHandle> m_rhi_images;

	std::vector<vk::Image> m_images;
	std::vector<vk::ImageView> m_views;

	// Sync objects per frame-in-flight slot (m_frame_index), independent of the swapchain image count.
	// The slot's present fence guards all three: once it signals, the present no longer waits on
	// m_render_finished[slot], and the submit that waited on m_acquire_semaphores[slot] has completed.
	struct FrameSync
	{
		vk::Semaphore acquire;         // Signaled by vkAcquireNextImageKHR, waited on by the frame's submit.
		vk::Semaphore render_finished; // Signaled by the frame's submit, waited on by the present.
		vk::Fence present_fence;       // Signaled when the present is done with its wait semaphore (swapchain_maintenance1).
		bool present_pending = false;  // A present with this fence was queued and its fence not yet waited on.
	};
	std::array<FrameSync, g_maxFramesInFlight> m_frame_sync;
	vk::Semaphore m_prev_acquire_semaphore;

	FrameSync& current_frame_sync() { return m_frame_sync[m_frame_index]; }
	void wait_pending_presents();

	uint64_t m_frame_index = 0;
	SwapchainDesc m_create_info;
	uint32_t m_width = 0;
	uint32_t m_height = 0;

	NativeWindow* m_window = nullptr;
	vk::SurfaceKHR m_surface;

	friend class VulkanRHI;
};

}

