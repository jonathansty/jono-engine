#pragma once

// T3.0 design (vulkan-port-plan.md). Implemented in T3.8. Replaces Engine/graphics/GraphicsDevice.* (which created
// the Dx11RenderInterface through the TypeManager) and the D3D parts of Renderer (swapchain, frame latency).
//
// Owns everything that exists once per GPU: the RHI, the swapchain, the per-frame resources, the image state tracker,
// the pipeline cache and the ImGui renderer. GlobalContext keeps a pointer to it (replaces m_render_interface).
//
// Threads:
//   init/deinit           main thread, before the graphics thread starts / after it has stopped.
//   begin_frame/end_frame graphics thread.
//   frame()               any thread, for enqueue_upload / defer_release (FrameResources documents which calls are
//                         thread-safe).
//
// Frame on the graphics thread (GraphicsThread.cpp):
//     RenderContext* ctx = device.begin_frame();   // nullptr: swapchain out of date or window minimised, skip frame
//     if (ctx) { renderer.draw_*(*ctx, frame); ...; device.end_frame(); }
//
// Frame latency: D3D11's waitable swapchain (max frame latency 2) is replaced by g_maxFramesInFlight = 2 fences in the
// RHI plus FrameResources waiting on the slot's previous submit, so the CPU is at most two frames ahead. The main
// thread's wait_for_frame_latency() becomes wait_for_frame_slot() with the same contract (blocks until the slot the
// next frame will use is free).

#include "gfx/rhi.h"

#include "DescriptorBindings.h"
#include "FrameResources.h"
#include "ImageStateTracker.h"
#include "PipelineCache.h"
#include "RenderContext.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>

struct SDL_Window;

namespace gfx
{
class ImGuiRenderer; // Source/RHI/imgui (T1.9)
}

namespace Graphics
{

struct GpuDeviceDesc
{
    SDL_Window* window = nullptr;
    bool vsync = true;
    // Swapchain colour format: sRGB, so the tonemap pass writes linear values and the hardware encodes, like the
    // D3D11 _SRGB render target view did.
    gfx::ColorFormat swapchain_format = gfx::ColorFormat::B8G8R8A8Srgb;
};

class GpuDevice final
{
public:
    // Shared samplers, mirroring Graphics.cpp's SamplerState 1:1 (T3.7 fills these). Note the "Clamp" ones are really
    // ClampToBorder with a white border (D3D11 border colour 1,1,1,1): the shadow lookups rely on that, outside the
    // map = lit. Vulkan has no arbitrary border colour without an extension, but OpaqueWhite is a built-in one.
    // Declared first: member declarations below use it, and a class member can't name a type declared after it.
    enum class Sampler : u8
    {
        MinMagMipLinear,      // linear, wrap
        MinMagMipPoint,       // point, wrap
        MinMagMipLinearClamp, // linear, border opaque white
        MinMagMipPointClamp,  // point, border opaque white
        Count
    };
    using SamplerSet = std::array<gfx::SamplerHandle, static_cast<u32>(Sampler::Count)>;

    // Main thread. Creates the RHI, swapchain, FrameResources, ImGui renderer. Asserts on failure (no GPU or no
    // Vulkan 1.4 is fatal; the log says which requirement failed).
    void init(GpuDeviceDesc const& desc);
    // Main thread after the graphics thread stopped. Waits for the GPU, then destroys in reverse order.
    void deinit();

    // Graphics thread. Acquires the swapchain image and the command buffer, runs FrameResources::begin_frame (uploads),
    // and marks the swapchain image Undefined in the tracker. Returns nullptr when the frame must be skipped; the
    // caller then calls nothing else for this frame.
    RenderContext* begin_frame();
    // Graphics thread. Submits (the RHI transitions the swapchain image to PresentSrc and presents) and records the
    // submit handle in FrameResources.
    void end_frame();

    // Main thread. Blocks (at most ~1 s) until the GPU has finished the submit that last used the frame slot the next
    // frame will use, so the main thread samples input only when the frame it produces has room. Replaces
    // Renderer::wait_for_frame_latency. A no-op until g_maxFramesInFlight frames have been submitted.
    void wait_for_frame_slot();

    // Graphics thread. Recreates the swapchain with the new present mode when it differs (vsync: FIFO, no vsync:
    // immediate; the RHI fixes the present mode at creation). Waits for the GPU first.
    void set_vsync(bool vsync);
    bool get_vsync() const { return m_vsync; }

    // Main thread, right after init. The sampler set is created by Engine's Graphics::create_shared_samplers (the
    // Graphics library cannot call into Engine), so the engine hands it over here.
    void set_shared_samplers(SamplerSet const& samplers) { m_samplers = samplers; }

    // Graphics thread: recreate on resize. Waits for the GPU first. Window-sized render targets are the Renderer's job
    // (Renderer::resize_swapchain calls this, then recreates its targets).
    void resize(u32 width, u32 height);

    gfx::ImageHandle const& get_swapchain_image() const;
    gfx::ColorFormat get_swapchain_format() const;
    u32 get_swapchain_width() const;
    u32 get_swapchain_height() const;

    FrameResources& frame() { return m_frame; }
    ImageStateTracker& images() { return m_images; }
    PipelineCache& pipelines() { return m_pipelines; }
    gfx::ImGuiRenderer& imgui() { return *m_imgui; }

    gfx::SamplerHandle const& get_sampler(Sampler s) const { return m_samplers[static_cast<u32>(s)]; }

private:
    // Recreates the swapchain after waiting for the GPU. Graphics thread (or main thread with the graphics thread idle).
    void recreate_swapchain();

    gfx::NativeWindow m_window{};
    bool m_vsync = true;
    gfx::ColorFormat m_swapchain_format = gfx::ColorFormat::B8G8R8A8Srgb;
    // Drawable size the swapchain was last (re)created for; a different drawable size triggers a recreate in begin_frame.
    u32 m_requested_width = 0;
    u32 m_requested_height = 0;
    bool m_is_initialized = false;

    // Serialises the RHI calls that recycle command buffers/fences (acquire, submit, swapchain recreate) against
    // wait_for_frame_slot polling is_ready from the main thread.
    std::mutex m_rhi_cs;
    // SubmitHandle::handle() of the last submit per frame slot, written by end_frame, read by wait_for_frame_slot.
    std::array<std::atomic<u64>, g_maxFramesInFlight> m_slot_submits{};
    std::atomic<u64> m_submitted_frames{ 0 };
    u32 m_slot = 0; // slot of the frame between begin_frame and end_frame
    gfx::SwapchainHandle m_swapchain;
    gfx::CommandBufferHandle m_cmd; // between begin_frame and end_frame

    ImageStateTracker m_images;
    FrameResources m_frame;
    PipelineCache m_pipelines;
    DescriptorBindings m_bindings;
    std::optional<RenderContext> m_ctx; // rebuilt every begin_frame (it holds a reference to m_cmd)

    std::unique_ptr<gfx::ImGuiRenderer> m_imgui;
    std::array<gfx::SamplerHandle, static_cast<u32>(Sampler::Count)> m_samplers{};
};

} // namespace Graphics
