#pragma once

// T3.0 design (vulkan-port-plan.md). Implemented in T3.2 (ImageStateTracker.cpp).
//
// Vulkan images have a layout, and every pass that uses an image in a different way (render target -> sampled
// texture -> copy source) needs a barrier that changes it. D3D11 did this for us. The tracker remembers the
// layout each image is in *at the current point of command recording*, so a pass only says what it needs:
//
//     ctx.images.require(ctx.cmd, m_hdr_target, gfx::ImageLayout::ShaderReadOnlyOptimal);
//
// and a barrier is recorded only when the layout actually changes.
//
// Granularity: whole image (all mips and layers). The only per-layer use, rendering the shadow cascades into one
// array layer each, keeps the whole array in DepthStencilAttachmentOptimal for all cascades and moves it to
// ShaderReadOnlyOptimal once afterwards, so per-layer tracking isn't needed.
//
// Threading: graphics thread only (the thread that records the frame's command buffer). Loader threads never see
// the tracker; their uploads run on the graphics thread through the UploadQueue (FrameResources.h), which calls
// set_layout() when an upload finishes.

#include "gfx/rhi.h"

#include <unordered_map>

namespace Graphics
{

class ImageStateTracker final
{
public:
    // Records a transition from the tracked layout to `layout` if they differ. Images the tracker has never
    // seen are treated as ImageLayout::Undefined (contents discarded), which is right for freshly created targets.
    void require(gfx::ICommandBuffer& cmd, gfx::ImageHandle const& image, gfx::ImageLayout layout);

    // Several images at once: one pipeline_barrier call instead of one per image.
    struct Requirement
    {
        gfx::ImageHandle const* image;
        gfx::ImageLayout layout;
    };
    void require(gfx::ICommandBuffer& cmd, std::initializer_list<Requirement> requirements);

    // Tells the tracker an image is in `layout` without recording anything. Used when something else changed the
    // layout: RHI::upload(image) (leaves ReadOnlyOptimal), the swapchain image at acquire (Undefined), RHI::submit
    // with a swapchain (PresentSrc), and the end of a render pass when the RHI transitions the resolve target.
    void set_layout(gfx::ImageHandle const& image, gfx::ImageLayout layout);

    gfx::ImageLayout get_layout(gfx::ImageHandle const& image) const;

    // Must be called before the image is destroyed, so a new image at the same address doesn't inherit its state.
    // FrameResources::defer_release does this for every image it releases.
    void forget(gfx::IRHIImage const* image);

private:
    // Keyed by the raw pointer: the tracker never keeps images alive.
    std::unordered_map<gfx::IRHIImage const*, gfx::ImageLayout> m_layouts;
};

} // namespace Graphics
