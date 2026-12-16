#include "engine.pch.h"
#include "GraphicsThread.h"

#include "Logging.h"
#include "Graphics.h"
#include "Perf.h"
#include "GpuDevice.h"
#include "GameEngine.h"
#include "Debug/MetricsOverlay.h"
#include "graphics/Renderer.h"
#include "graphics/RendererDebug.h"
#include "graphics/RenderFrame.h"
#include "graphics/ShaderCache.h"
#include "graphics/Shader.h"
#include "imgui/imgui_renderer.h"
#include "core/TextureResource.h"
#include "AbstractGame.h"

// Tracy frame set around building the RenderFrame snapshot (see sync)
static constexpr char c_build_frame_mark[] = "BuildFrame";

GraphicsThread::GraphicsThread()
  : Thread("Graphics")
  , m_stage(Stage::Initialization)
{
    ASSERT(!get_global_context()->m_graphics_thread);
    get_global_context()->m_graphics_thread = this;
}

void GraphicsThread::wait_for_stage(Stage stage)
{
    std::unique_lock lock(m_stage_changed_cs);
    m_stage_changed_cv.wait(lock, [this, stage]() { return m_stage == stage; });
}

void GraphicsThread::change_stage(Stage target_stage)
{
    std::lock_guard stage_guard(m_stage_changed_cs);
    m_stage = target_stage;
    m_stage_changed_cv.notify_all();
}

void GraphicsThread::run()
{
    ::SetThreadDescription(GetCurrentThread(), L"GraphicsThread");
    JONO_THREAD("GraphicsThread");

    m_running = true;

    change_stage(Stage::Initialization);

    LOG_INFO(Graphics, "Launching graphics thread...");

    GameEngine* engine = get_global_context()->m_engine;

    change_stage(Stage::Running);

    while (is_running())
    {
        // Wait until the engine has signalled a new frame is ready
        engine->m_signal_main_to_graphics.acquire();
        if (!is_running())
        {
            break;
        }

        do_frame();

        // Secondary frame set: the graphics thread's frames, next to the main thread's frames
        JONO_FRAME("Graphics");
    }
    change_stage(Stage::Cleanup);
    do_cleanup();
    LOG_INFO(Graphics, "Shutting down render thread...");
    change_stage(Stage::Terminated);
    m_running = false;
}

void GraphicsThread::sync()
{
    // Called between acquiring m_signal_graphics_to_main and releasing m_signal_main_to_graphics: the graphics thread is
    // idle, so the slot below (and everything the previous frame pointed at) is no longer in use.
    GlobalContext* context = get_global_context();
    GameEngine* engine = context->m_engine;
    ASSERT(std::this_thread::get_id() == GameEngine::s_main_thread_id);

    // Multi-viewport ImGui is not supported: ImGui::RenderPlatformWindowsDefault would have to run on the graphics
    // thread against draw data and platform windows that the main thread rebuilds at the same time.
    ASSERTMSG(!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable), "ImGui multi-viewports are not supported with the graphics thread");

    FrameSlot& slot = m_frame_slots[m_frame_index % c_frames_in_flight];

    // The frame that last used this slot is done: drop what it kept alive, then take over everything removed from the
    // world since the previous sync, because the previous frame may still have pointed at it.
    slot.deferred_releases.clear();
    engine->get_render_world()->take_pending_releases(slot.deferred_releases);

    if (engine->m_reload_shaders_requested)
    {
        engine->m_reload_shaders_requested = false;
        Graphics::ShaderCache::instance()->reload_changed();
    }

    slot.arena.reset();
    JONO_FRAME_START(c_build_frame_mark);
    slot.frame = build_frame(slot);
    JONO_FRAME_END(c_build_frame_mark);
    ASSERTMSG(slot.frame, "Render frame arena is out of memory");
    m_render_frame = slot.frame;
    ++m_frame_index;
}

// FrameArena::reset() runs no destructors, so everything copied into a RenderFrame has to be trivially destructible
static_assert(std::is_trivially_destructible_v<RenderFrame>);
static_assert(std::is_trivially_destructible_v<RenderWorldCamera>);
static_assert(std::is_trivially_destructible_v<RenderWorldLight>);
static_assert(std::is_trivially_destructible_v<MaterialParamOverride>);

RenderFrame* GraphicsThread::build_frame(FrameSlot& slot)
{
    JONO_EVENT();

    GameEngine* engine = get_global_context()->m_engine;
    Graphics::Renderer* renderer = engine->m_renderer.get();
    RenderWorld& world = *engine->get_render_world();
    FrameArena& arena = slot.arena;

    RenderFrame* frame = arena.create<RenderFrame>();
    if (!frame)
    {
        return nullptr;
    }

    frame->frame_index = m_frame_index;
    frame->use_d3d = engine->m_engine_cfg.use_d3d;
    frame->vsync_enabled = engine->m_vsync_enabled;
    frame->recreate_swapchain = engine->m_recreate_swapchain_requested;
    frame->window_size = uint2(static_cast<u32>(engine->m_window_width), static_cast<u32>(engine->m_window_height));
    frame->viewport = { engine->m_viewport_x, engine->m_viewport_y, engine->m_viewport_width, engine->m_viewport_height };
    frame->selected_object_id = engine->m_selected_object_id;
    frame->outline_width = renderer->get_outline_width();

    extern int g_debug_mode;
    frame->debug.debug_mode = g_debug_mode;
    frame->debug.enable_shadow_rendering = Graphics::g_enable_shadow_rendering;
    frame->debug.enable_cascade = { Graphics::g_enable_csm0, Graphics::g_enable_csm1, Graphics::g_enable_csm2, Graphics::g_enable_csm3 };
    frame->debug.force_all_visible = Graphics::RendererDebugTool::s_force_all_visible;
    frame->debug.show_shadow_debug = renderer->get_debug_tool()->get_show_shadow_debug();
    frame->debug.shadow_bias = Graphics::RendererDebugTool::s_shadow_bias;

    {
        auto lock = world.lock_all();

        // Instances
        RenderWorld::InstanceCollection const& instances = world.get_instances();
        size_t const count = instances.size();
        RenderFrame::Instances& out = frame->instances;
        out.object_ids = arena.alloc_array<u32>(count);
        out.transforms = arena.alloc_array<float4x4>(count);
        out.models = arena.alloc_array<ModelHandle const*>(count);
        out.material_params_versions = arena.alloc_array<u32>(count);
        out.material_params = arena.alloc_array<RenderParamView<MaterialParamOverride const>>(count);
        if (out.object_ids.size() != count || out.transforms.size() != count || out.models.size() != count || out.material_params_versions.size() != count || out.material_params.size() != count)
        {
            return nullptr;
        }

        for (size_t i = 0; i < count; ++i)
        {
            RenderWorldInstance const& inst = *instances[i];
            out.object_ids[i] = inst.m_object_id;
            out.transforms[i] = inst.m_transform;
            out.models[i] = inst.m_model.get();
            out.material_params_versions[i] = inst.get_material_params_version();

            // Copied, not referenced: the main thread may change the instance's parameters while this frame renders
            std::span<MaterialParamOverride const> params = inst.get_material_params();
            std::span<MaterialParamOverride> params_copy = arena.alloc_array<MaterialParamOverride>(params.size());
            if (params_copy.size() != params.size())
            {
                return nullptr;
            }
            std::copy(params.begin(), params.end(), params_copy.begin());
            out.material_params[i] = { params_copy, frame->frame_index };
        }

        // Cameras and lights are copied by value: the graphics thread updates them (aspect, cascades) for this frame only
        RenderWorld::CameraCollection const& cameras = world.get_cameras();
        if (!cameras.empty())
        {
            auto* camera_data = static_cast<RenderWorldCamera*>(arena.alloc(sizeof(RenderWorldCamera) * cameras.size(), alignof(RenderWorldCamera)));
            if (!camera_data)
            {
                return nullptr;
            }
            for (size_t i = 0; i < cameras.size(); ++i)
            {
                new (camera_data + i) RenderWorldCamera(*cameras[i]);
            }
            frame->cameras = { camera_data, cameras.size() };
        }
        frame->active_camera = world.get_active_camera();

        RenderWorld::LightCollection const& lights = world.get_lights();
        if (!lights.empty())
        {
            auto* light_data = static_cast<RenderWorldLight*>(arena.alloc(sizeof(RenderWorldLight) * lights.size(), alignof(RenderWorldLight)));
            if (!light_data)
            {
                return nullptr;
            }
            for (size_t i = 0; i < lights.size(); ++i)
            {
                new (light_data + i) RenderWorldLight(*lights[i]);
            }
            frame->lights = { light_data, lights.size() };
        }
    }

    // Overlays open right now. With this snapshot the graphics thread never walks the overlay manager's map while the
    // main thread registers or unregisters overlays.
    if (frame->use_d3d && engine->m_overlay_manager)
    {
        std::vector<DebugOverlay*> const overlays = engine->m_overlay_manager->get_overlays();
        size_t const open_count = std::count_if(overlays.begin(), overlays.end(), [](DebugOverlay const* overlay)
            { return overlay->get_visible(); });
        frame->overlays = arena.alloc_array<IOverlay*>(open_count);
        size_t idx = 0;
        for (DebugOverlay* overlay : overlays)
        {
            if (overlay->get_visible() && idx < frame->overlays.size())
            {
                frame->overlays[idx++] = overlay;
            }
        }
    }

    // The swapchain itself is resized by the graphics thread at the start of this frame (see do_frame), as requested by
    // frame->recreate_swapchain. This frame's UI was built against the old targets, so it is not rendered.
    frame->ui_target_generation = engine->m_ui_target_generation;

    release_imgui_draw_data(slot.draw_data);
    if (!frame->recreate_swapchain && clone_imgui_draw_data(slot.draw_data))
    {
        frame->imgui_draw_data = &slot.draw_data;
    }

    return frame;
}

bool GraphicsThread::clone_imgui_draw_data(ImDrawData& dst)
{
    ImDrawData const* src = ImGui::GetDrawData();
    if (!src || !src->Valid)
    {
        return false;
    }

    dst = *src;
    dst.CmdLists = nullptr;
    if (src->CmdListsCount > 0)
    {
        dst.CmdLists = new ImDrawList*[src->CmdListsCount];
        for (int i = 0; i < src->CmdListsCount; ++i)
        {
            dst.CmdLists[i] = src->CmdLists[i]->CloneOutput();
        }
    }
    return true;
}

void GraphicsThread::release_imgui_draw_data(ImDrawData& data)
{
    if (data.CmdLists)
    {
        for (int i = 0; i < data.CmdListsCount; ++i)
        {
            IM_DELETE(data.CmdLists[i]);
        }
        delete[] data.CmdLists;
        data.CmdLists = nullptr;
    }
    data.Clear();
}

void GraphicsThread::do_cleanup()
{
    for (FrameSlot& slot : m_frame_slots)
    {
        release_imgui_draw_data(slot.draw_data);
        slot.deferred_releases.clear();
        slot.frame = nullptr;
        slot.arena.reset();
    }
    m_render_frame = nullptr;
}

void GraphicsThread::do_frame()
{
    ASSERT(std::this_thread::get_id() == get_thread().get_id());

    GlobalContext* context = get_global_context();
    GameEngine* engine = context->m_engine;
    Graphics::GpuDevice* device = context->m_gpu_device;
    Graphics::Renderer* renderer = engine->m_renderer.get();

    RenderFrame& frame = *m_render_frame;

    // Present mode follows the engine's vsync flag. Rebuilds the swapchain when it changed (graphics thread, GPU idle).
    device->set_vsync(frame.vsync_enabled);

    // Swapchain resize requested by the main thread. Done here, on the thread that owns the device and every
    // window-sized target, before anything of this frame touches them. Renderer::resize_swapchain calls
    // GpuDevice::resize and then recreates its window-sized targets.
    if (frame.recreate_swapchain && frame.window_size.x > 0 && frame.window_size.y > 0)
    {
        JONO_EVENT("ResizeSwapchain");
        renderer->resize_swapchain(frame.window_size.x, frame.window_size.y);
    }

    // The UI in this frame shows the viewport texture it got from the renderer when it was built. If the targets were
    // recreated since (above, or in an earlier frame the UI did not wait for), that texture is gone: skip the UI once.
    if (frame.imgui_draw_data && frame.ui_target_generation != renderer->get_target_generation())
    {
        frame.imgui_draw_data = nullptr;
    }

    // nullptr: window minimised or the swapchain was out of date (and has been recreated). Nothing is recorded, but the
    // main thread still gets its handshake below, so it never stalls on a skipped frame.
    if (Graphics::RenderContext* ctx = device->begin_frame())
    {
        Perf::begin_frame(*ctx);
        render(*ctx, frame);
        Perf::end_frame(*ctx);
        present(*device, frame);
    }

    engine->m_signal_graphics_to_main.release();
}

void GraphicsThread::present(Graphics::GpuDevice& device, RenderFrame const& frame)
{
    UNREFERENCED_PARAMETER(frame); // vsync is applied by GpuDevice::set_vsync at the start of the frame

    GameEngine* engine = get_global_context()->m_engine;

    PrecisionTimer present_timer{};
    present_timer.reset();
    present_timer.start();

    JONO_EVENT();

    // Submits the frame's command buffer (the RHI transitions the swapchain image to PresentSrc) and presents.
    device.end_frame();

    // No ImGui::RenderPlatformWindowsDefault(): multi-viewports are disabled (asserted in sync), and the call reads ImGui
    // state that the main thread is rebuilding at the same time.

    present_timer.stop();
    engine->m_metrics_overlay->update_timer(MetricsOverlay::Timer::PresentCPU, present_timer.get_delta_time() * 1000.0);
}

void GraphicsThread::render(Graphics::RenderContext& ctx, RenderFrame& frame)
{
    GameEngine* engine = get_global_context()->m_engine;
    Graphics::Renderer* renderer = engine->m_renderer.get();

    JONO_EVENT();
    ctx.cmd.push_debug_label("Frame");

    Perf::FrameTiming timing{};
    if (Perf::collect_frame_timing(timing))
    {
        engine->m_metrics_overlay->update_timer(MetricsOverlay::Timer::RenderGPU, timing.gpu_ms);
        engine->m_metrics_overlay->update_timer(MetricsOverlay::Timer::RenderCPU, timing.cpu_ms);
    }

    // ported in M1/M3: the Renderer pass calls below keep their call sites. Each pass takes Graphics::RenderContext&
    // and records its own barriers (ctx.images.require) and render pass (ctx.cmd.begin_render_pass).
    renderer->begin_frame(ctx, frame);

    // Render 3D before 2D
    if (frame.use_d3d)
    {
        renderer->pre_render(ctx, frame);

        ctx.cmd.push_debug_label("Render");
        // Render the shadows
        if (frame.debug.enable_shadow_rendering)
        {
            renderer->draw_shadow_pass(ctx, frame);
        }

        // Mouse picking: only renders when the editor has a pick pending.
        renderer->draw_object_id_pass(ctx, frame);

        {
            ctx.cmd.push_debug_label("Main");
            renderer->draw_z_pre_pass(ctx, frame);
            renderer->draw_opaque_pass(ctx, frame);
            renderer->draw_debug_pass(ctx, frame);

            // Selection outline mask + jump flood. Only runs when the editor has something selected;
            // the outline itself is composited in draw_post.
            renderer->draw_outline_mask_pass(ctx, frame);
            ctx.cmd.pop_debug_label();
        }
        ctx.cmd.pop_debug_label();
    }

    renderer->draw_post(ctx, frame);
    renderer->end_frame(ctx);

    if (Graphics::GpuDevice* device = get_global_context()->m_gpu_device)
    {
        gfx::ImageHandle const& swapchain_image = device->get_swapchain_image();
        ctx.images.require(ctx.cmd, swapchain_image, gfx::ImageLayout::ColorAttachmentOptimal);

        gfx::RenderingAttachment color_attachment{
            .image = swapchain_image,
            .load_op = gfx::LoadOp::Clear,
            .store_op = gfx::StoreOp::Store,
            .clear = { .color = { 0.05f, 0.05f, 0.05f, 1.0f } },
        };
        ctx.cmd.begin_render_pass({
            .width = device->get_swapchain_width(),
            .height = device->get_swapchain_height(),
            .color_attachments = { color_attachment },
        });
        if (frame.imgui_draw_data)
        {
            ctx.cmd.push_debug_label("ImGui");
            device->imgui().render(ctx.cmd, frame.imgui_draw_data, ctx.frame_slot);
            ctx.cmd.pop_debug_label();
        }
        ctx.cmd.end_render_pass();
    }

    ctx.cmd.pop_debug_label();
}
