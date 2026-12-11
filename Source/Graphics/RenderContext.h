#pragma once

// T3.0 design (vulkan-port-plan.md). Replaces the D3D11 RenderContext (Dx11RenderContext) at the break (T3.1).
//
// Keeping the name RenderContext keeps the signatures of Renderer, the overlays' render_3d and the debug tools as
// they are; only what they do with the context changes. It is a bundle of references, created once per frame by
// GpuDevice::begin_frame and passed down by reference. Graphics thread only.
//
// The D3D11 context was a state machine: bind targets, then draw anywhere. Here every pass is explicit:
//
//     void Renderer::draw_opaque_pass(RenderContext& ctx, RenderFrame const& frame)
//     {
//         ctx.images.require(ctx.cmd, { { &m_hdr, ColorAttachmentOptimal }, { &m_depth, DepthStencilAttachmentOptimal } });
//         ctx.cmd.begin_render_pass({ .width = w, .height = h,
//                                     .color_attachments = { { .image = m_hdr, .load_op = gfx::LoadOp::Clear } },
//                                     .depth_attachment = { .image = m_depth, .load_op = gfx::LoadOp::Load } });
//         ctx.set_viewport(w, h);                 // negative-height viewport, see below
//         ctx.bindings.clear();
//         ... per draw: pipeline from m_pipelines.get(key), ctx.bindings.*, ctx.bindings.flush, ctx.cmd.draw_indexed
//         ctx.cmd.end_render_pass();
//     }
//
// Barriers between passes come only from ctx.images.require (images) and ctx.cmd.buffer_barrier (compute writes to
// a buffer that a later pass reads: Forward+ light lists).

#include "gfx/rhi.h"

#include "DescriptorBindings.h"
#include "FrameResources.h"
#include "ImageStateTracker.h"
#include "PipelineCache.h"

namespace Graphics
{

struct RenderContext
{
    gfx::ICommandBuffer& cmd;
    ImageStateTracker& images;
    FrameResources& frame;
    PipelineCache& pipelines;
    DescriptorBindings& bindings;

    // Current frame slot (0..g_maxFramesInFlight-1), for per-frame resources like timestamp pools.
    u32 frame_slot = 0;

    // Sets viewport + scissor for a w x h target. Uses a negative viewport height (y = h, height = -h) so clip space is
    // y-up like D3D11: shaders and projection matrices stay unchanged. Requires Vulkan 1.1 (core), so always available.
    void set_viewport(u32 width, u32 height, f32 min_depth = 0.0f, f32 max_depth = 1.0f);
    // Same, for a sub-rectangle (x, y from the top-left like D3D11 viewports).
    void set_viewport(f32 x, f32 y, f32 width, f32 height, f32 min_depth = 0.0f, f32 max_depth = 1.0f);
};

} // namespace Graphics
