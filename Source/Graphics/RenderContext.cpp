#include "graphics.pch.h"
#include "RenderContext.h"

namespace Graphics
{

void RenderContext::set_viewport(u32 width, u32 height, f32 min_depth, f32 max_depth)
{
    set_viewport(0.0f, 0.0f, static_cast<f32>(width), static_cast<f32>(height), min_depth, max_depth);
}

void RenderContext::set_viewport(f32 x, f32 y, f32 width, f32 height, f32 min_depth, f32 max_depth)
{
    // Negative height (VK_KHR_maintenance1, core in 1.1): the viewport is flipped so clip space stays y-up like D3D11.
    // The origin moves to the bottom edge of the rectangle for the flip.
    gfx::Viewport const viewport{ .x = x, .y = y + height, .width = width, .height = -height, .minDepth = min_depth, .maxDepth = max_depth };
    cmd.set_viewport(0, viewport);

    // Scissor is not flipped: a plain rectangle from the top-left.
    gfx::Rect2D const scissor{ .x = static_cast<s32>(x), .y = static_cast<s32>(y), .width = static_cast<u32>(width), .height = static_cast<u32>(height) };
    cmd.set_scissor(0, scissor);
}

} // namespace Graphics
