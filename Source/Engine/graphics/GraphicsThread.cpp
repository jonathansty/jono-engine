#include "engine.pch.h"
#include "GraphicsThread.h"

#include "Logging.h"
#include "Graphics.h"
#include "Perf.h"
#include "GameEngine.h"
#include "Debug/MetricsOverlay.h"
#include "graphics/Renderer.h"
#include "graphics/2DRenderContext.h"
#include "graphics/ShaderCache.h"
#include "graphics/Shader.h"
#include "core/TextureResource.h"
#include "AbstractGame.h"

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

    u64 frame = 0;
    while (is_running())
    {
        // Wait until the engine has signalled a new frame is ready
        engine->m_signal_main_to_graphics.acquire();
        if (!is_running())
        {
            break;
        }
        ++frame;
        OPTICK_FRAME_EVENT(Optick::FrameType::GPU);
        OPTICK_TAG("Frame", frame);
        do_frame();
    }
    change_stage(Stage::Cleanup);
    do_cleanup();
    LOG_INFO(Graphics, "Shutting down render thread...");
    change_stage(Stage::Terminated);
    m_running = false;
}

void GraphicsThread::sync()
{
    if (!m_vertex_shader)
    {
        using namespace Graphics;
        ShaderCreateParams params = ShaderCreateParams::vertex_shader("Source/Engine/shaders/Default2D.vx.hlsl");
        m_vertex_shader = ShaderCache::instance()->find_or_create(params);

        params = ShaderCreateParams::pixel_shader("Source/Engine/shaders/Default2D.px.hlsl");
        m_pixel_shader = ShaderCache::instance()->find_or_create(params);

        m_global_cb = ConstantBuffer::create(get_ri(), sizeof(Shaders::float4x4) + sizeof(Shaders::float4), true, BufferUsage::Dynamic);
    }

    // Setup the graphics thread parameters
    GlobalContext* context = get_global_context();
    GameEngine* engine = context->m_engine;
    ASSERT(std::this_thread::get_id() == GameEngine::s_main_thread_id);

    m_frame_data.vsync_enabled = engine->m_vsync_enabled;
    m_frame_data.recreate_swapchain = engine->m_recreate_swapchain_requested;
    m_frame_data.render_world = *engine->get_render_world();
    m_frame_data.engine_cfg = engine->m_engine_cfg;
    m_frame_data.debug_physics_rendering = engine->m_debug_physics_rendering;

    m_frame_data.viewport_size = uint2(static_cast<u32>(engine->get_viewport_size().x), static_cast<u32>(engine->get_viewport_size().y));
    m_frame_data.window_size = uint2(static_cast<u32>(engine->get_window_size().x), static_cast<u32>(engine->get_window_size().y));

#if FEATURE_2D
    if (engine->m_d2d_render_context.is_valid())
    {
        m_frame_data.render_2d_data.draw_commands = engine->m_d2d_render_context->get_commands();
        m_frame_data.render_2d_data.total_indices = engine->m_d2d_render_context->m_total_indices;
        m_frame_data.render_2d_data.total_vertices = engine->m_d2d_render_context->m_total_vertices;
        m_frame_data.render_2d_data.projection_matrix = engine->m_d2d_render_context->m_projection_matrix;
    }
#endif

    // #TODO: Fix this hacky stuff.
    // The reason it's hacky is because of multithreading. We copy main thread imgui commands so when we resize the swapchain
    // we can no longer rely on those. For swapchain resizes we should somehow create a sync point before the main thread does a frame.
    if (m_frame_data.recreate_swapchain)
    {
        Graphics::Renderer* renderer = get_global_context()->m_engine->m_renderer.get();
        renderer->resize_swapchain(engine->m_window_width, engine->m_window_height);
        m_frame_data.recreate_swapchain = false;
        ImDrawData* gt_draw_data = &m_frame_data.draw_data;
        gt_draw_data->Clear();
    }
    else
    {
        // Copy over ImDrawData for next frame
        ImDrawData* draw_data = ImGui::GetDrawData();
        ImDrawData* gt_draw_data = &m_frame_data.draw_data;
        if (gt_draw_data->CmdLists != nullptr)
        {
            for (int i = 0; i < gt_draw_data->CmdListsCount; i++)
            {
                delete gt_draw_data->CmdLists[i];
            }
            delete gt_draw_data->CmdLists;
            gt_draw_data->CmdLists = nullptr;
        }
        gt_draw_data->Clear();
        {
            *gt_draw_data = *draw_data;
            gt_draw_data->CmdLists = new ImDrawList*[draw_data->CmdListsCount];
            for (int i = 0; i < draw_data->CmdListsCount; i++)
            {
                gt_draw_data->CmdLists[i] = draw_data->CmdLists[i]->CloneOutput();
            }
        }
    }
}

void GraphicsThread::do_cleanup()
{
    m_frame_data.render_world.clear();
    m_vertex_shader = nullptr;
    m_pixel_shader = nullptr;
    m_global_cb = nullptr;
}

void GraphicsThread::do_frame()
{
    ASSERT(std::this_thread::get_id() == get_thread().get_id());

    GameEngine* engine = get_global_context()->m_engine;
    Graphics::Renderer* renderer = engine->m_renderer.get();

    RenderContext& ctx = get_ri()->begin_context();
    Perf::begin_frame(ctx);

    if (m_frame_data.recreate_swapchain)
    {
        renderer->resize_swapchain(engine->m_window_width, engine->m_window_height);
    }

    render(ctx);
    present(ctx);

    engine->m_signal_graphics_to_main.release();
}

void GraphicsThread::present(RenderContext& ctx)
{
    RenderInterface* ri = get_ri();
    GameEngine* engine = get_global_context()->m_engine;
    Graphics::Renderer* renderer = engine->m_renderer.get();

    PrecisionTimer present_timer{};
    present_timer.reset();
    present_timer.start();

    JONO_EVENT();
    auto d3d_swapchain = renderer->get_raw_swapchain();

    size_t idx = Perf::get_current_frame_resource_index();

    // Present
    GPU_MARKER(&ctx, "DrawEnd");
    u32 flags = 0;
    if (!m_frame_data.vsync_enabled)
    {
        flags |= DXGI_PRESENT_ALLOW_TEARING;
    }
    ctx.set_target(GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid());

    ri->present(d3d_swapchain, m_frame_data.vsync_enabled ? 1 : 0, flags);

    auto& timer = engine->m_gpu_timings[idx];
    timer.end(ctx);
    Perf::end_frame(ctx);

    // Render all other imgui windows
    ImGui::RenderPlatformWindowsDefault();

    present_timer.stop();
    engine->m_metrics_overlay->update_timer(MetricsOverlay::Timer::PresentCPU, present_timer.get_delta_time() * 1000.0);
}

void GraphicsThread::render(RenderContext& ctx)
{
    // JonS: When recreating swapchain imgui is a bit broken at the moment. Therefore skip imgui rendering till next frame
    bool do_imgui = !m_frame_data.recreate_swapchain;
    RenderWorld& world = m_frame_data.render_world;

    GameEngine* engine = get_global_context()->m_engine;
    Graphics::Renderer* renderer = engine->m_renderer.get();

    JONO_EVENT();
    GPU_SCOPED_EVENT(&ctx, "Frame");

    // Process the previous frame gpu timers here to allow our update thread to run first
    // #TODO: Move to graphics thread
    if (Perf::can_collect())
    {
        JONO_EVENT("PerfCollect");
        size_t current = Perf::get_previous_frame_resource_index();

        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT timestamp_disjoint;
        UINT64 start;
        UINT64 end;

        if (Perf::collect_disjoint(get_ri()->get_dx11_device_context(), timestamp_disjoint))
        {
            auto& timing_data = engine->m_gpu_timings[current];
            f64 cpu_time;
            timing_data.flush(get_ri()->get_dx11_device_context(), start, end, cpu_time);

            f64 diff = static_cast<f64>(end - start) / static_cast<f64>(timestamp_disjoint.Frequency);
            engine->m_metrics_overlay->update_timer(MetricsOverlay::Timer::RenderGPU, static_cast<f32>(diff * 1000.0));
            engine->m_metrics_overlay->update_timer(MetricsOverlay::Timer::RenderCPU, static_cast<f32>(cpu_time * 1000.0));
        }
    }

    size_t idx = Perf::get_current_frame_resource_index();

    // Begin frame gpu timer
    auto& timer = engine->m_gpu_timings[idx];
    timer.begin(ctx);

    renderer->begin_frame(ctx);

    // Render 3D before 2D
    EngineCfg const& cfg = m_frame_data.engine_cfg;
    if (cfg.use_d3d)
    {
        renderer->pre_render(ctx, world);

        GPU_SCOPED_EVENT(&ctx, "Render");
        // Render the shadows
        if (Graphics::g_enable_shadow_rendering)
        {
            renderer->draw_shadow_pass(ctx, world);
        }

        // Mouse picking: only renders when the editor has a pick pending. Runs before the main passes
        // because it rebinds the render target and the post pass relies on the opaque pass's target staying bound.
        renderer->draw_object_id_pass(ctx, world);

        {
            GPU_SCOPED_EVENT(&ctx, "Main");
            renderer->draw_z_pre_pass(ctx, world);
            renderer->draw_opaque_pass(ctx, world);

            // Selection outline mask + jump flood. Only runs when the editor has something selected;
            // the outline itself is composited in draw_post.
            renderer->draw_outline_mask_pass(ctx, world);
        }
    }

    // Render Direct2D to the swapchain
    if (cfg.use_d2d)
    {
#if FEATURE_D2D
        render_d2d(ctx);
#else
        LOG_ERROR(System, "Trying to use D2D but the build isn't compiled with D2D enabled!");
        DebugBreak();
#endif
    }

    std::shared_ptr<OverlayManager> overlay_manager = nullptr;
    if (cfg.use_d3d)
    {
        overlay_manager = engine->m_overlay_manager;
    }
    renderer->draw_post(ctx, world, overlay_manager, do_imgui);
    renderer->end_frame(ctx);
}

#if FEATURE_D2D
void GraphicsThread::render_d2d(RenderContext& ctx)
{
    // #TODO: Revisit thread safety here. Remove engine->m_default_font
    GameEngine* engine = get_global_context()->m_engine;
    Graphics::Renderer* renderer = engine->m_renderer.get();

    // Plan to modernize the 2D and deprecate Direct2D
    // 1. Collect all the draw commands in buffers and capture the required data
    // 2. during end_paint 'flush' draw commands and create required vertex buffers
    // 3. Execute each draw command binding the right buffers and views
    FrameData::Render2DData& render_data = m_frame_data.render_2d_data;
    std::vector<Graphics::DrawCmd>& commands = render_data.draw_commands;

    // Execute all the 2D draw commands
    {
        using namespace Graphics;
        GPU_SCOPED_EVENT(&ctx, "D2D:Paint");

        // First construct the necessary caching
        {
            std::vector<SimpleVertex2D> vertices;
            std::vector<u32> indices;

            vertices.reserve(render_data.total_vertices);
            indices.reserve(render_data.total_indices);

            for (DrawCmd& cmd : commands)
            {
                cmd.idx_offset = static_cast<u32>(indices.size());
                cmd.vertex_offset = static_cast<u32>(vertices.size());

                for (SimpleVertex2D const& vert : cmd.vertex_buffer)
                {
                    vertices.push_back(vert);
                }

                for (u32 const& index : cmd.idx_buffer)
                {
                    indices.push_back(index);
                }
            }

            if (render_data.total_vertices > render_data.current_vertices)
            {
                if (render_data.vertex_buffer.is_valid())
                {
                    get_ri()->release_resource(render_data.vertex_buffer);
                }
                render_data.current_vertices = render_data.total_vertices;

                CD3D11_BUFFER_DESC desc = CD3D11_BUFFER_DESC(render_data.current_vertices * sizeof(SimpleVertex2D), D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE, 0, sizeof(SimpleVertex2D));
                D3D11_SUBRESOURCE_DATA initial_data{};
                initial_data.pSysMem = vertices.data();
                render_data.vertex_buffer = get_ri()->create_buffer(desc, &initial_data, "2D Dynamic Vertex Buffer");
            }
            else if (render_data.total_vertices > 0)
            {
                void* p_data = ctx.map(render_data.vertex_buffer);

                SimpleVertex2D* data = static_cast<SimpleVertex2D*>(p_data);
                memcpy(data, vertices.data(), vertices.size() * sizeof(SimpleVertex2D));
                ctx.unmap(render_data.vertex_buffer);
            }

            if (render_data.total_indices > render_data.current_indices)
            {
                if (render_data.index_buffer.is_valid())
                {
                    get_ri()->release_resource(render_data.index_buffer);
                }
                render_data.current_indices = render_data.total_indices;

                CD3D11_BUFFER_DESC desc = CD3D11_BUFFER_DESC(render_data.current_indices * sizeof(u32), D3D11_BIND_INDEX_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE, 0, 0);
                D3D11_SUBRESOURCE_DATA initial_data{};
                initial_data.pSysMem = indices.data();
                render_data.index_buffer = get_ri()->create_buffer(desc, &initial_data);
            }
            else if (render_data.total_indices > 0)
            {
                void* p_data = ctx.map(render_data.index_buffer);
                u32* data = static_cast<u32*>(p_data);
                memcpy(data, indices.data(), indices.size() * sizeof(u32));
                ctx.unmap(render_data.index_buffer);
            }
        }

        {
            Viewport viewport{};
            viewport.x = 0.0f;
            viewport.y = 0.0f;
            viewport.width = static_cast<f32>(renderer->get_drawable_width());
            viewport.height = static_cast<f32>(renderer->get_drawable_height());
            viewport.min_z = 0.0f;
            viewport.max_z = 1.0f;

            TRect<u32> rect = TRect<u32>{ static_cast<u32>(viewport.x), static_cast<u32>(viewport.y), static_cast<u32>(viewport.x) + static_cast<u32>(viewport.width), static_cast<u32>(viewport.y) + static_cast<u32>(viewport.height) };
            ctx.set_viewports({ viewport });
            ctx.set_scissor_rects({ rect });

            ctx.set_index_buffer(render_data.index_buffer, DXGI_FORMAT_R32_UINT, 0);

            GraphicsResourceHandle rtv = renderer->get_raw_output_rtv();
            ctx.set_target(rtv, GraphicsResourceHandle::invalid());

            ctx.set_vertex_buffers(0, { render_data.vertex_buffer }, { sizeof(SimpleVertex2D) }, { 0 });

            ctx.set_input_layout(m_vertex_shader->get_input_layout());
            ctx.set_primitive_topology(PrimitiveTopology::TriangleList);

            ctx.set_vertex_shader(m_vertex_shader->as<ID3D11VertexShader>().Get());
            ctx.set_pixel_shader(m_pixel_shader->as<ID3D11PixelShader>().Get());

            ctx.set_constant_buffers(ShaderStage::Vertex, 0, { m_global_cb->get_buffer() });

            GraphicsResourceHandle rss = Graphics::get_rasterizer_state(RasterizerState::CullNone);
            GraphicsResourceHandle bss = Graphics::get_blend_state(BlendState::AlphaBlend);
            GraphicsResourceHandle dss = Graphics::get_depth_stencil_state(DepthStencilState::NoDepth);
            ctx.set_rasterizer_state(rss);
            ctx.set_blend_state(bss, {}, 0xFFFFFF);
            ctx.set_depth_stencil_state(dss, 0);

            GraphicsResourceHandle samplers = Graphics::get_sampler_state(SamplerState::MinMagMipLinear);
            ctx.set_samplers(ShaderStage::Pixel, 0, { samplers });
            for (DrawCmd const& cmd : render_data.draw_commands)
            {
                if (cmd.type == DrawCmd::Command::Mesh)
                {
                    GraphicsResourceHandle srv = cmd.texture_srv ? cmd.texture_srv : TextureHandle::white()->get_srv();
                    ctx.set_shader_resources(ShaderStage::Pixel, 0, { srv });

                    float4x4 wv = cmd.world_view_matrix;
                    float4x4 result = hlslpp::mul(wv, render_data.projection_matrix);
                    result._13 = 0.0f;
                    result._23 = 0.0f;
                    result._33 = 1.0f;
                    result._43 = 0.0f;

                    // Copy matrix to shader
                    struct DrawData
                    {
                        Shaders::float4x4 mat;
                        Shaders::float4 colour;
                    };

                    DrawData* dst = static_cast<DrawData*>(m_global_cb->map(ctx));
                    dst->mat = Shaders::float4x4(result);
                    dst->colour = cmd.colour;
                    m_global_cb->unmap(ctx);

                    ctx.draw_indexed(static_cast<UINT>(cmd.idx_buffer.size()), static_cast<UINT>(cmd.idx_offset), static_cast<UINT>(cmd.vertex_offset));
                }
                else if (cmd.type == DrawCmd::Command::Clear)
                {
                    f32 const* color = reinterpret_cast<f32 const*>(&cmd.data[0]);
                    ctx.clear_render_target(rtv, float4(color[0], color[1], color[2], color[3]));
                }
            }
        }
    }
}
#endif
