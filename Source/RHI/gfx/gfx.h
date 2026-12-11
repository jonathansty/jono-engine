#pragma once

#include "rhi.h"

namespace gfx::helpers
{

	void begin_swapchain_render_pass(ICommandBuffer& cb, SwapchainHandle swapchain, ImageHandle depth_image = nullptr, bool do_clear = false);
    void begin_render_pass(ICommandBuffer& cb, ImageHandle color_target, ImageHandle depth_target, bool do_clear = false);

}

