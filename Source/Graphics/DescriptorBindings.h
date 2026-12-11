#pragma once

// T3.0 design (vulkan-port-plan.md, decision D5). Implemented in T3.2 (DescriptorBindings.cpp).
//
// Replaces the D3D11 "slot" binding calls (VSSetConstantBuffers, PSSetShaderResources, PSSetSamplers, ...). All
// shader resources live in descriptor set 0 and are written with push descriptors right before a draw/dispatch.
// The slot numbers stay the D3D register numbers the shaders already use; the shaders map them to Vulkan bindings
// with the offsets below (CommonShared.h, VK_BINDING_OFFSET_*). Keep both sides in sync.
//
//     b0..b3   constant buffers   -> bindings  0..3
//     t0..t15  textures/buffers   -> bindings  4..19
//     u0..u3   storage (UAV)      -> bindings 20..23
//     s0..s3   samplers           -> bindings 24..27
//
// Usage: set what the next draw needs, then flush. Bindings persist across draws until changed, like D3D11.
//
//     ctx.bindings.cb(Buffer_Global, global_alloc);
//     ctx.bindings.srv(4, albedo_image);
//     ctx.bindings.sampler(0, m_linear_wrap);
//     ctx.bindings.flush(ctx.cmd, pipeline);   // pushes only what the pipeline's shaders declare
//     ctx.cmd.draw_indexed(...);
//
// flush() writes only the bindings the pipeline was reflected to use (IRHIPipeline push-descriptor binding mask,
// RHI task T3.13). Writing a binding the layout doesn't contain is a validation error, and a binding the shader
// uses but nobody set is reported once per pipeline (log) and bound to a default resource (black texture /
// zeroed constants) so a missing bind never crashes the GPU.

#include "gfx/rhi.h"

#include "FrameResources.h"

#include <array>
#include <unordered_set>

namespace Graphics
{

namespace BindingOffset
{
constexpr u32 ConstantBuffer = 0;
constexpr u32 ShaderResource = 4;
constexpr u32 UnorderedAccess = 20;
constexpr u32 Sampler = 24;
constexpr u32 Count = 28;
} // namespace BindingOffset

class DescriptorBindings final
{
public:
    // Outside any frame, after the RHI is up / after the GPU is idle and before the RHI shuts down (GpuDevice).
    // init creates the default resources with a blocking upload, which must not happen while a frame is recording.
    void init();
    void deinit();

    // `slot` is the D3D register number (b/t/u/s). Passing nullptr / an empty allocation clears the slot.
    void cb(u32 slot, ConstantAllocation const& alloc);
    void srv(u32 slot, gfx::ImageHandle const& image);                                       // Sampled image
    void srv(u32 slot, gfx::BufferHandle const& buffer, u64 offset = 0, u64 range = 0);     // StructuredBuffer<T>
    void uav(u32 slot, gfx::ImageHandle const& image);                                       // RWTexture
    void uav(u32 slot, gfx::BufferHandle const& buffer, u64 offset = 0, u64 range = 0);     // RWStructuredBuffer<T>
    void sampler(u32 slot, gfx::SamplerHandle const& sampler);

    // Resets every slot (start of each pass, so a pass never depends on what an earlier pass left bound).
    void clear();

    // Pushes the set slots that `pipeline` uses. Images are pushed with the layout the ImageStateTracker has them in
    // (srv: ShaderReadOnlyOptimal, uav: General); the caller makes sure they were require()d first.
    void flush(gfx::ICommandBuffer& cmd, gfx::PipelineHandle const& pipeline);

private:
    void report_missing(gfx::IRHIPipeline const* pipeline, u64 missing_mask);

    std::array<gfx::PushDescriptorWrite, BindingOffset::Count> m_writes{};
    u32 m_set_mask = 0; // bit per binding

    // Bound in place of bindings a pipeline uses but nobody set. Created in init, destroyed in deinit.
    gfx::ImageHandle m_default_image;   // 1x1 black texture
    gfx::BufferHandle m_default_buffer; // zeroed constants
    gfx::SamplerHandle m_default_sampler;
    std::unordered_set<gfx::IRHIPipeline const*> m_reported; // pipelines already logged for missing bindings
};

} // namespace Graphics
