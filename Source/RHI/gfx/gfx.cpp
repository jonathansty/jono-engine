#include "rhi.pch.h"
#include "gfx.h"

void gfx::helpers::begin_swapchain_render_pass(ICommandBuffer& cb, SwapchainHandle swapchain, ImageHandle depth_image /*= nullptr*/, bool do_clear /*= false*/)
{
    begin_render_pass(cb, swapchain->get_rhi_image(), depth_image, do_clear);
}

void gfx::helpers::begin_render_pass(ICommandBuffer& cb, ImageHandle color_target, ImageHandle depth_target, bool do_clear /*= false*/)
{
	cb.begin_render_pass(gfx::RenderingBeginInfo{
        .width = color_target->get_width(),
        .height = color_target->get_height(),
        .color_image = color_target,
        .depth_image = depth_target,
        .clear_color = do_clear,
        .clear_depth = do_clear
    });
	cb.set_scissor(0, { {.width = color_target->get_width(), .height = color_target->get_height() } });
	cb.set_viewport(0, { gfx::Viewport{.width = (float)color_target->get_width(), .height = (float)color_target->get_height(), .minDepth = 0.0f, .maxDepth = 1.0f} });
}
