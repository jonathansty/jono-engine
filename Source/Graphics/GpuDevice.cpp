#include "graphics.pch.h"
#include "GpuDevice.h"

#include "Logging.h"

#include "gfx/pipeline_registry.h"
#include "gfx/shader_cache.h"
#include "imgui/imgui_renderer.h"

#include <chrono>
#include <thread>

#include <SDL.h>
#include <SDL_vulkan.h>

namespace Graphics
{

namespace
{

// Window drawable size in pixels, which is what the swapchain extent follows.
void get_drawable_size(void* sdl_window, u32& width, u32& height)
{
    int w = 0;
    int h = 0;
    SDL_Vulkan_GetDrawableSize(static_cast<SDL_Window*>(sdl_window), &w, &h);
    width = static_cast<u32>(w > 0 ? w : 0);
    height = static_cast<u32>(h > 0 ? h : 0);
}

} // namespace

void GpuDevice::init(GpuDeviceDesc const& desc)
{
    ASSERT(!m_is_initialized);
    ASSERTMSG(desc.window, "GpuDevice::init needs the SDL window (created with SDL_WINDOW_VULKAN)");

    m_window.sdl_window = desc.window;
    m_vsync = desc.vsync;

    gfx::RHI* rhi = gfx::RHI::get();
    rhi->initialize(m_window);

    // After the RHI: the shader cache asks the device whether descriptor heaps are enabled.
    gfx::ShaderCache::get().init();
    gfx::PipelineRegistry::get().init();

    // window = nullptr: the swapchain uses the surface the RHI made for the main window.
    m_swapchain = rhi->create_swapchain({ .window = nullptr, .enable_vsync = m_vsync, .color_format = desc.swapchain_format });
    ASSERTMSG(m_swapchain, "Failed to create the swapchain");
    m_swapchain_format = m_swapchain->get_color_format();
    get_drawable_size(m_window.sdl_window, m_requested_width, m_requested_height);

    m_frame.init(m_images);
    m_bindings.init(); // blocking upload of the default image: before the first frame starts recording

    // Needs the ImGui context to exist already (builds and uploads the font atlas): fonts must be added before this.
    m_imgui = std::make_unique<gfx::ImGuiRenderer>();
    m_imgui->initialize(m_swapchain_format);

    m_is_initialized = true;
    LOG_INFO(Graphics, "GpuDevice initialised: swapchain {}x{}, vsync {}", m_swapchain->get_width(), m_swapchain->get_height(), m_vsync);
}

void GpuDevice::deinit()
{
    if (!m_is_initialized)
    {
        return;
    }

    gfx::RHI* rhi = gfx::RHI::get();
    rhi->wait_idle();

    m_ctx.reset();
    m_cmd.reset();

    if (m_imgui)
    {
        m_imgui->deinitialize();
        m_imgui.reset();
    }

    // Pipelines go through defer_release, and FrameResources::deinit drops every deferred handle after waiting.
    m_pipelines.clear(m_frame);
    m_bindings.deinit();
    m_frame.deinit();

    for (gfx::SamplerHandle& sampler : m_samplers)
    {
        if (sampler)
        {
            rhi->destroy(sampler);
        }
        sampler.reset();
    }

    if (m_swapchain)
    {
        rhi->destroy(m_swapchain);
        m_swapchain.reset();
    }

    gfx::PipelineRegistry::get().deinit();
    gfx::ShaderCache::get().deinit();

    rhi->deinitialize();
    gfx::g_RHI.reset();

    m_is_initialized = false;
}

RenderContext* GpuDevice::begin_frame()
{
    ASSERT(m_is_initialized);
    ASSERT(!m_cmd);

    gfx::RHI* rhi = gfx::RHI::get();

    // Minimised: the drawable is 0x0 and no swapchain can be made for it.
    u32 drawable_width = 0;
    u32 drawable_height = 0;
    get_drawable_size(m_window.sdl_window, drawable_width, drawable_height);
    if (drawable_width == 0 || drawable_height == 0)
    {
        return nullptr;
    }

    // The window changed size (or the last present reported the swapchain out of date): rebuild, skip this frame.
    // Compared with the size we last built for, not the swapchain's own extent, so a surface that clamps the extent
    // doesn't make every frame skip.
    if (m_swapchain->requires_update() || drawable_width != m_requested_width || drawable_height != m_requested_height)
    {
        m_requested_width = drawable_width;
        m_requested_height = drawable_height;
        recreate_swapchain();
        return nullptr;
    }

    {
        std::lock_guard lock(m_rhi_cs);
        m_swapchain->begin_frame();
    }
    if (m_swapchain->requires_update())
    {
        // Acquire reported out of date: nothing was acquired, rebuilt on the next frame.
        return nullptr;
    }

    {
        std::lock_guard lock(m_rhi_cs);
        m_cmd = rhi->acquire_command_buffer();
    }

    // Waits for this slot's previous submit, releases its deferred handles, resets its rings, runs queued uploads.
    m_slot = m_frame.begin_frame(*m_cmd);

    // The acquired image has undefined contents; the first pass that writes it transitions from Undefined.
    m_images.set_layout(m_swapchain->get_rhi_image(), gfx::ImageLayout::Undefined);

    m_ctx.emplace(RenderContext{ *m_cmd, m_images, m_frame, m_pipelines, m_bindings, m_slot });
    return &*m_ctx;
}

void GpuDevice::end_frame()
{
    ASSERT(m_cmd);

    gfx::RHI* rhi = gfx::RHI::get();

    gfx::SubmitHandle submit;
    {
        std::lock_guard lock(m_rhi_cs);
        // Transitions the swapchain image to PresentSrc, submits and presents.
        submit = rhi->submit(m_cmd, m_swapchain);
    }
    m_images.set_layout(m_swapchain->get_rhi_image(), gfx::ImageLayout::PresentSrc);

    m_slot_submits[m_slot].store(submit.empty() ? 0 : submit.handle(), std::memory_order_release);
    m_submitted_frames.fetch_add(1, std::memory_order_release);
    m_frame.end_frame(submit);

    m_ctx.reset();
    m_cmd.reset();
}

void GpuDevice::wait_for_frame_slot()
{
    if (!m_is_initialized)
    {
        return;
    }

    // The slot the next frame will use is (frames submitted) % g_maxFramesInFlight, and its handle is the submit from
    // g_maxFramesInFlight frames ago. Nothing to wait for during the first frames.
    u64 const submitted = m_submitted_frames.load(std::memory_order_acquire);
    if (submitted < g_maxFramesInFlight)
    {
        return;
    }
    u64 const handle = m_slot_submits[submitted % g_maxFramesInFlight].load(std::memory_order_acquire);
    if (handle == 0)
    {
        return;
    }

    JONO_EVENT("WaitFrameSlot");

    // Polls instead of RHI::wait: the graphics thread owns the RHI, and is_ready is only safe against the calls that
    // recycle command buffers while m_rhi_cs is held. 1 s timeout: never hang the main thread if the GPU stalls.
    gfx::RHI* rhi = gfx::RHI::get();
    gfx::SubmitHandle const submit(handle);
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (std::chrono::steady_clock::now() < deadline)
    {
        {
            std::lock_guard lock(m_rhi_cs);
            if (rhi->is_ready(submit))
            {
                return;
            }
        }
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
}

void GpuDevice::recreate_swapchain()
{
    gfx::RHI* rhi = gfx::RHI::get();
    std::lock_guard lock(m_rhi_cs);
    rhi->wait_idle();
    rhi->recreate_swapchain(m_swapchain);
    m_swapchain_format = m_swapchain->get_color_format();
}

void GpuDevice::resize(u32 width, u32 height)
{
    ASSERT(m_is_initialized);

    LOG_VERBOSE(Graphics, "Resizing swapchain to {}x{}", width, height);
    get_drawable_size(m_window.sdl_window, m_requested_width, m_requested_height);
    recreate_swapchain();
}

void GpuDevice::set_vsync(bool vsync)
{
    if (!m_is_initialized || vsync == m_vsync)
    {
        return;
    }

    // The RHI fixes the present mode when it creates the swapchain, so changing it means a new swapchain.
    gfx::RHI* rhi = gfx::RHI::get();
    {
        std::lock_guard lock(m_rhi_cs);
        rhi->wait_idle();
        rhi->destroy(m_swapchain);
        m_swapchain = rhi->create_swapchain({ .window = nullptr, .enable_vsync = vsync, .color_format = m_swapchain_format });
    }
    ASSERTMSG(m_swapchain, "Failed to recreate the swapchain for the new present mode");
    m_vsync = vsync;
    get_drawable_size(m_window.sdl_window, m_requested_width, m_requested_height);
}

gfx::ImageHandle const& GpuDevice::get_swapchain_image() const
{
    return m_swapchain->get_rhi_image();
}

gfx::ColorFormat GpuDevice::get_swapchain_format() const
{
    return m_swapchain_format;
}

u32 GpuDevice::get_swapchain_width() const
{
    return m_swapchain->get_width();
}

u32 GpuDevice::get_swapchain_height() const
{
    return m_swapchain->get_height();
}

} // namespace Graphics
