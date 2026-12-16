#include "engine.pch.h"
#include "Renderer.h"

#include <SDL2/SDL.h>

#include "imgui/imgui_renderer.h"

#include "CommandLine.h"
#include "core/Material.h"
#include "core/MaterialResource.h"
#include "graphics/ShaderCache.h"
#include "Logging.h"
#include "RenderWorld.h"
#include "RenderFrame.h"

#include "GameEngine.h"

#include "Debug.h"
#include "RendererDebug.h"

#include "Graphics/ShaderStage.h"

#include "Memory.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "shaders/CommonShared.h"
#include "graphics/StructuredBuffer.h"

namespace Graphics
{

namespace
{
struct alignas(16) FPlusCB
{
    float4x4 projection_inv;
    float4x4 view;
    s32 num_tiles_x;
    s32 num_tiles_y;
    s32 number_of_lights;
    s32 pad0;
};
static_assert(sizeof(FPlusCB) == 144);
} // namespace

void Renderer::init(GpuDevice& device, EngineCfg const& settings, GameCfg const& game_settings, Cli::CommandLine const& cmdline)
{
    UNREFERENCED_PARAMETER(cmdline);
    MEMORY_TAG(MemoryCategory::Graphics);

    m_device = &device;
    m_visibility = std::make_unique<class VisibilityManager>();

    m_frame_stats = {};

    m_msaa = settings.msaa;
    m_engine_settings = settings;
    m_game_settings = game_settings;

    switch (m_msaa)
    {
        case MSAAMode::Msaa2x:
            m_sample_count = 2;
            break;
        case MSAAMode::Msaa4x:
            m_sample_count = 4;
            break;
        case MSAAMode::Off:
        default:
            m_sample_count = 1;
            break;
    }

    m_depth_format = gfx::RHI::get()->get_supported_depth_format({ gfx::ColorFormat::D32Sfloat, gfx::ColorFormat::D16Unorm });

    m_debug_tool = std::make_unique<RendererDebugTool>(this);
    GameEngine::instance()->get_overlay_manager()->register_overlay(m_debug_tool.get());

    m_cb_global = ConstantBuffer::create(sizeof(GlobalCB));
    m_cb_model = ConstantBuffer::create(sizeof(ModelCB));
    m_cb_debug = ConstantBuffer::create(sizeof(DebugCB));
    m_cb_post = ConstantBuffer::create(sizeof(PostCB));
    m_cb_outline = ConstantBuffer::create(sizeof(OutlineCB));

    // 1x1 staging buffers used to read back the object id under the cursor without stalling.
    // Independent of the window size, so they live as long as the renderer.
    for (u32 i = 0; i < c_pick_readback_count; ++i)
    {
        std::string const name = fmt::format("ObjectId Readback {}", i);
        m_pick_readbacks[i] = {};
        m_pick_readbacks[i].staging = gfx::RHI::get()->create_buffer({
            .debug_name = name,
            .size = sizeof(u32),
            .usage_flags = gfx::BufferUsageBits::TransferDst,
            .allocation_flags = gfx::BufferAllocationBits::HostAccessRandom | gfx::BufferAllocationBits::CreateMapped,
        });
    }

    // One light buffer per frame slot to prevent CPU/GPU write races across frames in flight.
    static_assert(sizeof(ProcessedLight) == 64);
    for (u32 i = 0; i < g_maxFramesInFlight; ++i)
    {
        m_light_buffers[i] = GPUStructuredBuffer::create(sizeof(ProcessedLight), c_max_lights, true, nullptr, "LightBuffer");
    }
    m_fplus_cb = ConstantBuffer::create(sizeof(FPlusCB));

    // Zero-filled fallback storage buffer for Forward+ SRVs (t9/t10) before M4 allocates the per-tile buffers.
    {
        std::vector<u32> zeros(131072, 0);
        m_dummy_zero_buffer = GPUStructuredBuffer::create(sizeof(u32), zeros.size(), true, zeros.data(), "DummyZeroBuffer");
    }

    prepare_shadow_pass();
}

void Renderer::init_for_window(SDL_Window* window)
{
    MEMORY_TAG(MemoryCategory::Graphics);

    ASSERT(!m_window);
    ASSERT(m_device);
    m_window = window;

    u32 const w = std::max(1u, m_device->get_swapchain_width());
    u32 const h = std::max(1u, m_device->get_swapchain_height());

    m_drawable_area_width = w;
    m_drawable_area_height = h;

    // Initially start out with the window as our viewport. This will most likely get
    // resized when ImGui creates our viewport control.
    m_viewport_pos = { 0.0f, 0.0f };
    m_viewport_width = w;
    m_viewport_height = h;

    create_window_targets(w, h);
}

void Renderer::deinit()
{
    MEMORY_TAG(MemoryCategory::Graphics);

    if (m_debug_tool)
    {
        if (m_device)
        {
            m_debug_tool->release(m_device->frame());
        }
        GameEngine::instance()->get_overlay_manager()->unregister_overlay(m_debug_tool.get());
        m_debug_tool.reset();
    }

    release_frame_resources();

    if (m_device)
    {
        m_device->frame().defer_release(std::move(m_shadow_map));
        for (PickReadback& readback : m_pick_readbacks)
        {
            m_device->frame().defer_release(std::move(readback.staging));
            readback = {};
        }
    }
    m_shadow_map.reset();
    for (PickReadback& readback : m_pick_readbacks)
    {
        readback = {};
    }

    for (std::unique_ptr<GPUStructuredBuffer>& light_buffer : m_light_buffers)
    {
        light_buffer.reset();
    }
    m_tile_light_index_buffer.reset();
    m_per_tile_info_buffer.reset();
    m_tile_buffer_capacity = 0;
    m_dummy_zero_buffer.reset();
    m_fplus_cb.reset();

    m_cb_global.reset();
    m_cb_model.reset();
    m_cb_debug.reset();
    m_cb_post.reset();
    m_cb_outline.reset();

    m_fplus_cull_shader.reset();
    m_object_id_ps.reset();
    m_outline_mask_ps.reset();
    m_outline_jfa_init_ps.reset();
    m_outline_jfa_step_ps.reset();
    m_outline_composite_ps.reset();
    m_fullscreen_vs.reset();
    m_post_vx_shader.reset();
    m_post_px_shader.reset();

    m_frame_instance_states.clear();
    m_instance_states.clear();
    m_draw_calls.clear();
    m_visibility.reset();

    m_device = nullptr;
}

void Renderer::create_window_targets(u32 w, u32 h)
{
    ASSERT(m_device);

    release_frame_resources();

    gfx::RHI* rhi = gfx::RHI::get();

    m_hdr_target = rhi->create_image({
        .debug_name = "HDR Target",
        .width = w,
        .height = h,
        .format = gfx::ColorFormat::R16G16B16A16Sfloat,
        .usage = gfx::ImageUsageFlagBits::ColorAttachment | gfx::ImageUsageFlagBits::Sampled | gfx::ImageUsageFlagBits::TransferSrc,
        .sample_count = m_sample_count,
    });

    m_hdr_resolved = rhi->create_image({
        .debug_name = "HDR Resolved",
        .width = w,
        .height = h,
        .format = gfx::ColorFormat::R16G16B16A16Sfloat,
        .usage = gfx::ImageUsageFlagBits::ColorAttachment | gfx::ImageUsageFlagBits::Sampled | gfx::ImageUsageFlagBits::TransferDst,
        .sample_count = 1,
    });

    m_sdr_target = rhi->create_image({
        .debug_name = "SDR Target",
        .width = w,
        .height = h,
        .format = gfx::ColorFormat::R8G8B8A8Srgb,
        .usage = gfx::ImageUsageFlagBits::ColorAttachment | gfx::ImageUsageFlagBits::Sampled,
        .sample_count = 1,
    });

    m_depth_target = rhi->create_image({
        .debug_name = "Main Depth",
        .width = w,
        .height = h,
        .format = m_depth_format,
        .usage = gfx::ImageUsageFlagBits::DepthStencilAttachment | gfx::ImageUsageFlagBits::Sampled | gfx::ImageUsageFlagBits::TransferSrc,
        .sample_count = m_sample_count,
    });

    m_depth_copy = rhi->create_image({
        .debug_name = "Main Depth Copy",
        .width = w,
        .height = h,
        .format = m_depth_format,
        .usage = gfx::ImageUsageFlagBits::DepthStencilAttachment | gfx::ImageUsageFlagBits::Sampled | gfx::ImageUsageFlagBits::TransferDst,
        .sample_count = 1,
    });

    create_object_id_targets(w, h);
    create_outline_targets(w, h);

    m_hdr_targets = {};
    m_hdr_targets.colors[0] = gfx::ColorFormat::R16G16B16A16Sfloat;
    m_hdr_targets.color_count = 1;
    m_hdr_targets.depth = m_depth_format;
    m_hdr_targets.sample_count = static_cast<u8>(m_sample_count);

    m_depth_only_targets = {};
    m_depth_only_targets.color_count = 0;
    m_depth_only_targets.depth = m_depth_format;
    m_depth_only_targets.sample_count = static_cast<u8>(m_sample_count);

    m_sdr_targets = {};
    m_sdr_targets.colors[0] = gfx::ColorFormat::R8G8B8A8Srgb;
    m_sdr_targets.color_count = 1;
    m_sdr_targets.depth = gfx::ColorFormat::Undefined;
    m_sdr_targets.sample_count = 1;

    m_object_id_targets = {};
    m_object_id_targets.colors[0] = gfx::ColorFormat::R32Uint;
    m_object_id_targets.color_count = 1;
    m_object_id_targets.depth = m_depth_format;
    m_object_id_targets.sample_count = 1;

    m_outline_mask_targets = {};
    m_outline_mask_targets.colors[0] = gfx::ColorFormat::R8G8Unorm;
    m_outline_mask_targets.color_count = 1;
    m_outline_mask_targets.depth = m_depth_format;
    m_outline_mask_targets.sample_count = static_cast<u8>(m_sample_count);

    m_outline_jfa_targets = {};
    m_outline_jfa_targets.colors[0] = gfx::ColorFormat::R16G16Uint;
    m_outline_jfa_targets.color_count = 1;
    m_outline_jfa_targets.depth = gfx::ColorFormat::Undefined;
    m_outline_jfa_targets.sample_count = 1;

    // Publish the new viewport texture for the main thread's UI. The generation bump comes last (release), so a main thread
    // that reads the new generation (acquire) also sees the new texture. A UI built against an older generation is not
    // rendered (see GraphicsThread::do_frame): its draw data may still point at the texture released above.
    m_viewport_imgui_tex_id = m_device->imgui().register_texture(m_sdr_target, gfx::ImageLayout::ShaderReadOnlyOptimal);
    m_published_output_tex_id.store(m_viewport_imgui_tex_id, std::memory_order_relaxed);
    m_target_generation.fetch_add(1, std::memory_order_release);
}

void Renderer::release_frame_resources()
{
    if (m_viewport_imgui_tex_id && m_device)
    {
        m_device->imgui().unregister_texture(m_viewport_imgui_tex_id);
        m_viewport_imgui_tex_id = nullptr;
        m_published_output_tex_id.store(nullptr, std::memory_order_relaxed);
    }

    if (m_device)
    {
        m_device->frame().defer_release(std::move(m_hdr_target));
        m_device->frame().defer_release(std::move(m_hdr_resolved));
        m_device->frame().defer_release(std::move(m_sdr_target));
        m_device->frame().defer_release(std::move(m_depth_target));
        m_device->frame().defer_release(std::move(m_depth_copy));
    }

    m_hdr_target.reset();
    m_hdr_resolved.reset();
    m_sdr_target.reset();
    m_depth_target.reset();
    m_depth_copy.reset();

    release_object_id_targets();
    release_outline_targets();
}

void Renderer::resize_swapchain(u32 w, u32 h)
{
    ASSERT(m_window);
    ASSERT(m_device);

    LOG_VERBOSE(Graphics, "Resizing swapchain to {}x{}", w, h);

    m_device->resize(w, h);

    u32 const actual_w = std::max(1u, m_device->get_swapchain_width());
    u32 const actual_h = std::max(1u, m_device->get_swapchain_height());
    m_drawable_area_width = actual_w;
    m_drawable_area_height = actual_h;

    create_window_targets(actual_w, actual_h);
}

MaterialInstance const* Renderer::InstanceState::get_material(Model const* in_model, u32 idx) const
{
    if (idx < material_overrides.size() && material_overrides[idx])
    {
        return material_overrides[idx].get();
    }
    return in_model->get_material(idx);
}

void Renderer::update_instance_states(RenderFrame const& frame)
{
    JONO_EVENT();

    RenderFrame::Instances const& instances = frame.instances;
    m_frame_instance_states.assign(instances.size(), nullptr);

    for (u32 i = 0; i < instances.size(); ++i)
    {
        ModelHandle const* model_handle = instances.models[i];
        InstanceState& state = m_instance_states[instances.object_ids[i]];
        state.last_seen_frame = frame.frame_index;

        // Object ids are never reused, but be safe if an instance's model is ever swapped in place
        if (state.model != model_handle)
        {
            state = InstanceState{};
            state.model = model_handle;
            state.last_seen_frame = frame.frame_index;
        }

        if (!model_handle || !model_handle->is_loaded())
        {
            continue;
        }

        Model const* model = model_handle->get();
        if (!model || !model->is_ready())
        {
            continue;
        }

        if (!state.is_finalised)
        {
            // Once per instance, after its model finished loading
            state.material_overrides.resize(model->get_material_count());
            for (u32 m = 0; m < model->get_material_count(); ++m)
            {
                model->get_material(m)->update();
            }
            state.material_params_version = 0;
            state.is_finalised = true;
        }

        // Apply parameter overrides to the renderer's own material instances when they changed on the main thread
        u32 const params_version = instances.material_params_versions[i];
        if (params_version != state.material_params_version)
        {
            for (MaterialParamOverride const& param : instances.material_params[i].get(frame.frame_index))
            {
                if (param.material_index >= state.material_overrides.size())
                {
                    continue;
                }

                std::shared_ptr<MaterialInstance>& material = state.material_overrides[param.material_index];
                if (!material)
                {
                    material = std::make_shared<MaterialInstance>();
                    material->bind(model->get_material(param.material_index));
                }

                // An unknown name would crash MaterialInstance::update (it dereferences the lookup)
                if (!material->find_parameter(Identifier64(param.parameter)))
                {
                    continue;
                }

                if (param.component_count == 1)
                {
                    material->set_param_float(Identifier64(param.parameter), param.value.x);
                }
                else
                {
                    material->set_param_float3(Identifier64(param.parameter), param.value.xyz);
                }
            }

            for (std::shared_ptr<MaterialInstance> const& material : state.material_overrides)
            {
                if (material)
                {
                    material->update();
                }
            }
            state.material_params_version = params_version;
        }

        m_frame_instance_states[i] = &state;
    }

    // Drop the state of instances that left the world. Their models may already be released, so don't touch them.
    std::erase_if(m_instance_states, [&frame](auto const& entry)
        { return entry.second.last_seen_frame != frame.frame_index; });
}

void Renderer::pre_render(RenderContext& ctx, RenderFrame& frame)
{
    JONO_EVENT();
    GPU_SCOPED_EVENT(&ctx, "PreRender");

    // Update the debug buffers
    {
        DebugCB debug_data{};
        debug_data.visualize_mode = static_cast<u32>(frame.debug.debug_mode);
        m_cb_debug->write(debug_data);
    }

    // Update the cameras
    for (RenderWorldCamera& cam : frame.cameras)
    {
        // Update our view camera to properly match the viewport aspect
        cam.set_aspect(static_cast<f32>(m_viewport_width) / static_cast<f32>(m_viewport_height));
        cam.update();
    }

    // Finalise newly loaded instances and apply material overrides
    update_instance_states(frame);

    // Skip if no cameras are present yet.
    if (frame.cameras.empty())
    {
        return;
    }

    // Update directional light frustums, NEEDS to happen before visibility
    RenderWorldLight* directional_light = nullptr;
    {
        // Retrieve the first directional light in the render world
        auto it = std::find_if(frame.lights.begin(), frame.lights.end(), [](RenderWorldLight const& light)
            { return light.is_directional() && light.get_casts_shadow(); });
        if (it != frame.lights.end())
        {
            directional_light = &*it;
        }

        if (directional_light && directional_light->get_casts_shadow())
        {
            float4x4 const light_space = directional_light->get_view();
            float3 const direction = hlslpp::normalize(directional_light->get_view_direction().xyz);

            std::array<CascadeInfo, MAX_CASCADES> matrices{};
            for (u32 i = 0; i < MAX_CASCADES; ++i)
            {
                Math::Frustum box_light = get_cascade_frustum(frame.cameras[0], i, MAX_CASCADES);

                // Transform to light view space
                box_light.transform(light_space);

                // Calculate the extents (in light space)
                float4 min_extents = box_light.m_corners[0];
                float4 max_extents = box_light.m_corners[0];

                for (u32 j = 1; j < box_light.m_corners.size(); ++j)
                {
                    float4 const pos_light = box_light.m_corners[j];
                    min_extents = hlslpp::min(pos_light, min_extents);
                    max_extents = hlslpp::max(pos_light, max_extents);
                }

                float3 center = ((min_extents + max_extents) * 0.5f).xyz;
                float3 const extents = ((max_extents - min_extents) * 0.5f).xyz;

                f32 const z_range = max_extents.z - min_extents.z;
                f32 const z_pullback = std::max(z_range * 5.0f, 100.0f);

                center = hlslpp::mul(float4(center, 1.0f), hlslpp::inverse(light_space)).xyz;
                float3 const new_center = center - direction * z_pullback;
                float4x4 const new_projection = float4x4::orthographic(hlslpp::projection(hlslpp::frustum(-extents.x, extents.x, -extents.y, extents.y, 0.0f, z_pullback + z_range * 0.5f), hlslpp::zclip::zero));
                float3 const cascade_up = (std::abs(static_cast<f32>(hlslpp::dot(direction, float3{ 0.0f, 1.0f, 0.0f }))) > 0.99f)
                    ? float3{ 0.0f, 0.0f, 1.0f }
                    : float3{ 0.0f, 1.0f, 0.0f };
                float4x4 const new_view = float4x4::look_at(new_center, center, cascade_up);

                // The ortho projection maps 2 * extents onto c_shadow_map_size texels
                f32 const texel_world_size = 2.0f * std::max<f32>(extents.x, extents.y) / static_cast<f32>(c_shadow_map_size);

                matrices[i] = { center, new_view, new_projection, hlslpp::mul(new_view, new_projection), texel_world_size };
            }

            directional_light->update_cascades(matrices);
        }
    }

    // Register our visible instances and calculate visibilities
    {
        JONO_EVENT("Visibility");
        m_visibility->reset();

        for (u32 i = 0; i < frame.instances.size(); ++i)
        {
            if (m_frame_instance_states[i])
            {
                m_visibility->add_instance(i);
            }
        }

        VisibilityParams params{};
        params.force_all_visible = frame.debug.force_all_visible;
        params.frustum[*VisibilityFrustum::Main] = get_frustum_world(frame, 0);

        if (directional_light && directional_light->get_casts_shadow())
        {
            for (int i = 0; i < MAX_CASCADES; ++i)
            {
                params.frustum[*VisibilityFrustum::CSM0 + i] = Math::Frustum::from_vp(directional_light->get_cascade(i).vp);
            }
        }
        m_visibility->run(frame, params);
    }

    // Light culling step is scheduled here.
    // 1. CPU frustum culling (fill this frame slot's light buffer)
    {
        ScopedBufferAccess access{ m_light_buffers[ctx.frame_slot].get() };
        ProcessedLight* light_data = static_cast<ProcessedLight*>(access.get_ptr());
        u32 n_lights = 0;
        u32 n_directional_lights = 0;
        for (RenderWorldLight const& light : frame.lights)
        {
            if (!light.is_directional())
            {
                if (n_lights < c_max_lights)
                {
                    ProcessedLight& data = *light_data;
                    data = {};
                    data.position = light.get_position();
                    data.direction = Shaders::float3(hlslpp::normalize(light.get_view_direction().xyz));
                    data.range = light.get_range();
                    data.color = light.get_colour();
                    data.cone = hlslpp::cos(float1(light.get_cone_angle()));
                    data.outer_cone = hlslpp::cos(float1(light.get_outer_cone_angle()));

                    using LightType = RenderWorldLight::LightType;
                    switch (light.get_type())
                    {
                        case LightType::Point:
                            data.flags |= LIGHT_TYPE_POINT;
                            break;
                        case LightType::Spot:
                            data.flags |= LIGHT_TYPE_SPOT;
                            break;
                    }

                    ++n_lights;
                    ++light_data;
                }
            }
            else
            {
                ++n_directional_lights;
            }
        }
        m_num_lights = n_lights;
        m_num_directional_lights = n_directional_lights;
    }

    // 2. Forward+ GPU Tiled culling runs after Z-prepass in draw_opaque_pass (using m_depth_copy).
}

void Renderer::draw_view(RenderContext& ctx, RenderFrame const& frame, RenderPass pass)
{
    GPU_SCOPED_EVENT(&ctx, "Renderer::render_view");

    RenderWorldCamera const* camera = frame.get_view_camera();
    if (!camera)
    {
        return;
    }

    ViewParams params{};
    params.debug_mode = m_debug_mode;
    params.proj = camera->get_proj();
    params.view = camera->get_view();
    params.view_position = camera->get_position();
    params.view_direction = camera->get_view_direction().xyz;
    params.reverse_z = false;
    params.pass = pass;

    params.viewport.x = 0.0f;
    params.viewport.y = 0.0f;
    params.viewport.width = static_cast<f32>(m_viewport_width);
    params.viewport.height = static_cast<f32>(m_viewport_height);
    params.viewport.minDepth = 0.0f;
    params.viewport.maxDepth = 1.0f;

    ctx.set_viewport(0.0f, 0.0f, static_cast<f32>(m_viewport_width), static_cast<f32>(m_viewport_height));

    draw_world(ctx, frame, params);
}

void Renderer::draw_world(RenderContext& ctx, RenderFrame const& frame, ViewParams const& params)
{
    std::string const pass_name = render_pass_to_string(params.pass);
    GPU_SCOPED_EVENT(&ctx, pass_name.c_str());

    ctx.bindings.clear();

    ctx.bindings.sampler(Sampler_Linear, m_device->get_sampler(GpuDevice::Sampler::MinMagMipLinear));
    ctx.bindings.sampler(Sampler_Point, m_device->get_sampler(GpuDevice::Sampler::MinMagMipPoint));
    ctx.bindings.sampler(Sampler_ClampLinear, m_device->get_sampler(GpuDevice::Sampler::MinMagMipLinearClamp));
    ctx.bindings.sampler(Sampler_ClampPoint, m_device->get_sampler(GpuDevice::Sampler::MinMagMipPointClamp));

    GlobalCB global_cb{};
    global_cb.ambient.ambient = float4(0.02f, 0.02f, 0.02f, 1.0f);

    global_cb.proj = params.proj;
    global_cb.view = params.view;
    global_cb.inv_view = hlslpp::inverse(params.view);
    global_cb.inv_proj = hlslpp::inverse(params.proj);
    global_cb.inv_view_projection = hlslpp::inverse(hlslpp::mul(params.view, params.proj));
    global_cb.view_direction = float4(params.view_direction, 0.0f);
    global_cb.view_pos = float4(params.view_position, 1.0f);

    global_cb.vp.vp_top_x = params.viewport.x;
    global_cb.vp.vp_top_y = params.viewport.y;
    global_cb.vp.vp_half_width = params.viewport.width * 0.5f;
    global_cb.vp.vp_half_height = params.viewport.height * 0.5f;
    global_cb.vp.vp_min_depth = params.viewport.minDepth;
    global_cb.vp.vp_max_depth = params.viewport.maxDepth;

    global_cb.num_directional_lights = std::min<u32>(m_num_directional_lights, MAX_DIRECTIONAL_LIGHTS);
    global_cb.num_lights = m_num_lights;
    global_cb.num_tiles_x = m_num_tiles_x;

    u32 dir_light_idx = 0;
    for (RenderWorldLight const& light : frame.lights)
    {
        if (light.is_directional() && dir_light_idx < MAX_DIRECTIONAL_LIGHTS)
        {
            DirectionalLightInfo& info = global_cb.lights[dir_light_idx++];
            info.direction = float4(light.get_view_direction().xyz, 0.0f);
            info.colour = float4(light.get_colour(), 1.0f);
            info.light_space = float4x4::identity();
            if (m_shadows_enabled && light.get_casts_shadow() && !frame.cameras.empty())
            {
                f32 const n = frame.cameras[0].get_near();
                f32 const f = frame.cameras[0].get_far();
                info.num_cascades = MAX_CASCADES;
                info.shadow_normal_offset = m_shadow_bias.normal_offset;
                for (u32 j = 0; j < MAX_CASCADES; ++j)
                {
                    f32 const z1 = n * pow(f / n, static_cast<f32>(j + 1) / static_cast<f32>(MAX_CASCADES));
                    CascadeInfo const& cascade = light.get_cascade(j);
                    info.cascade_distance[j] = float4(z1, cascade.texel_world_size, 0.0f, 0.0f);
                    info.cascade[j] = cascade.vp;
                }
            }
            else
            {
                info.num_cascades = 0;
                info.shadow_normal_offset = 0.0f;
                for (u32 j = 0; j < MAX_CASCADES; ++j)
                {
                    info.cascade_distance[j] = float4(0.0f);
                    info.cascade[j] = float4x4::identity();
                }
            }
        }
    }

    m_cb_global->write(global_cb);
    m_cb_global->bind(ctx.bindings, Buffer_Global);
    m_cb_debug->bind(ctx.bindings, Buffer_Debug);

    if (params.pass == RenderPass::Opaque)
    {
        ctx.bindings.srv(Texture_CSM, m_shadow_map);
        ctx.bindings.srv(Texture_Depth, m_depth_copy);
        if (m_light_buffers[ctx.frame_slot])
        {
            ctx.bindings.srv(Texture_Lights, m_light_buffers[ctx.frame_slot]->get_buffer());
        }
        gfx::BufferHandle const tile_index_buf = m_tile_light_index_buffer
            ? m_tile_light_index_buffer->get_buffer()
            : (m_dummy_zero_buffer ? m_dummy_zero_buffer->get_buffer() : gfx::BufferHandle{});
        gfx::BufferHandle const tile_info_buf = m_per_tile_info_buffer
            ? m_per_tile_info_buffer->get_buffer()
            : (m_dummy_zero_buffer ? m_dummy_zero_buffer->get_buffer() : gfx::BufferHandle{});
        ctx.bindings.srv(Texture_ForwardPlusPerTileLightIndex, tile_index_buf);
        ctx.bindings.srv(Texture_ForwardPlusTileInfo, tile_info_buf);
    }

    float4x4 const vp = hlslpp::mul(params.view, params.proj);

    {
        JONO_EVENT("GenerateDrawCalls");

        VisibilityFrustum frustum = VisibilityFrustum::Main;
        if (is_shadow_pass(params.pass))
        {
            u32 const cascade_idx = static_cast<u32>(params.pass) - static_cast<u32>(RenderPass::ShadowCSM0);
            frustum = static_cast<VisibilityFrustum>(static_cast<u32>(VisibilityFrustum::CSM0) + cascade_idx);
        }
        std::vector<u32> const& instances = m_visibility->get_visible_instances(frustum);
        m_draw_calls.reserve(instances.size());
        m_draw_calls.clear();

        for (u32 inst_idx : instances)
        {
            if (inst_idx >= m_frame_instance_states.size())
            {
                continue;
            }

            InstanceState const* state = m_frame_instance_states[inst_idx];
            if (!state)
            {
                continue;
            }

            ModelHandle const* model_handle = frame.instances.models[inst_idx];
            if (!model_handle || !model_handle->is_loaded())
            {
                continue;
            }

            Model const* model = model_handle->get();
            if (!model || !model->is_ready())
            {
                continue;
            }

            u32 const object_id = frame.instances.object_ids[inst_idx];
            if (is_outline_pass(params.pass) && object_id != m_outline_draw_object_id)
            {
                continue;
            }
            std::vector<Mesh> const& meshes = model->get_meshes();
            for (u32 mesh_idx = 0; mesh_idx < static_cast<u32>(meshes.size()); ++mesh_idx)
            {
                Mesh const& mesh = meshes[mesh_idx];
                DrawCall dc{};
                dc.transform = frame.instances.transforms[inst_idx];
                dc.index_buffer = model->get_index_buffer();
                // Stream index == ModelVertexStreamType == pipeline vertex binding (see PipelineCache.cpp).
                static_assert(Model::c_vertex_stream_count <= MAX_VERTEX_STREAMS);
                dc.num_vertex_streams = Model::c_vertex_stream_count;
                for (u32 stream = 0; stream < Model::c_vertex_stream_count; ++stream)
                {
                    dc.vertex_streams[stream] = model->get_vertex_stream(static_cast<ModelVertexStreamType>(stream));
                }

                dc.input_layout_flags = model->get_element_usages(mesh_idx);
                dc.material = state->get_material(model, mesh.material_index);
                dc.first_index = mesh.first_index;
                dc.first_vertex = mesh.first_vertex;
                dc.index_count = mesh.index_count;
                dc.object_id = object_id;
#ifdef _DEBUG
                dc.model = model;
#endif
                m_draw_calls.push_back(dc);
            }
        }
    }

    JONO_EVENT("Submit");

    for (DrawCall const& dc : m_draw_calls)
    {
        if (!dc.material)
        {
            continue;
        }

        ModelCB model_cb{};
        model_cb.world = dc.transform;
        model_cb.wv = hlslpp::mul(model_cb.world, params.view);
        model_cb.wvp = hlslpp::mul(model_cb.world, vp);
        model_cb.object_id = dc.object_id;
        m_cb_model->write(model_cb);
        m_cb_model->bind(ctx.bindings, Buffer_Model);

        bool const shadow_pass = is_shadow_pass(params.pass);

        PipelineKey key{};
        if (shadow_pass)
        {
            key.targets = m_shadow_targets;
            key.depth = DepthPreset::LessEqual;
        }
        else
        {
            key.targets = (params.pass == RenderPass::ZPrePass) ? m_depth_only_targets : m_hdr_targets;
            key.depth = (params.pass == RenderPass::ZPrePass)
                ? (params.reverse_z ? DepthPreset::GreaterEqual : DepthPreset::LessEqual)
                : DepthPreset::Equal;
        }
        key.blend = BlendPreset::Default;

        dc.material->apply(ctx, key, dc.input_layout_flags, params);

        if (params.pass == RenderPass::ObjectId)
        {
            key.targets = m_object_id_targets;
            key.depth = params.reverse_z ? DepthPreset::GreaterEqual : DepthPreset::LessEqual;
            key.blend = BlendPreset::Default;
            key.ps = m_object_id_ps ? m_object_id_ps->get_handle() : gfx::ShaderHandle{};
        }
        else if (params.pass == RenderPass::OutlineCoverage)
        {
            key.targets = m_outline_mask_targets;
            key.depth = DepthPreset::NoDepth;
            key.blend = BlendPreset::WriteRed;
            key.ps = m_outline_mask_ps ? m_outline_mask_ps->get_handle() : gfx::ShaderHandle{};
        }
        else if (params.pass == RenderPass::OutlineVisible)
        {
            key.targets = m_outline_mask_targets;
            key.depth = DepthPreset::LessEqualReadOnly;
            key.blend = BlendPreset::WriteGreen;
            key.ps = m_outline_mask_ps ? m_outline_mask_ps->get_handle() : gfx::ShaderHandle{};
        }

        if (shadow_pass)
        {
            if (!dc.material->is_double_sided())
            {
                switch (m_shadow_bias.cull_mode)
                {
                    case ShadowBiasSettings::CullMode::Back:
                        key.raster = RasterPreset::CullBack;
                        break;
                    case ShadowBiasSettings::CullMode::Front:
                        key.raster = RasterPreset::CullFront;
                        break;
                    case ShadowBiasSettings::CullMode::None:
                        key.raster = RasterPreset::CullNone;
                        break;
                }
            }
            key.depth_bias_constant = static_cast<f32>(m_shadow_bias.depth_bias);
            key.depth_bias_slope = m_shadow_bias.slope_scaled_depth_bias;
            key.depth_bias_clamp = m_shadow_bias.depth_bias_clamp;
        }

        gfx::PipelineHandle pipeline = ctx.pipelines.get(key);
        if (!pipeline || !pipeline->is_valid())
        {
            continue;
        }

        ctx.cmd.bind(pipeline, {});
        ctx.bindings.flush(ctx.cmd, pipeline);

        // Bind only the streams the pipeline reads. key.vertex_layout is what the vertex shader consumes (from
        // reflection, set in Material::apply), so a depth-only pass binds just positions unless its shader also reads,
        // for example, UV0 for alpha testing.
        for (u32 stream = 0; stream < dc.num_vertex_streams; ++stream)
        {
            ModelVertexStream const& vertex_stream = dc.vertex_streams[stream];
            if (any(vertex_stream.layout & key.vertex_layout))
            {
                ctx.cmd.bind_vertex_buffers(stream, { vertex_stream.buffer }, { 0ull });
            }
        }

        ctx.cmd.bind_index_buffer(dc.index_buffer, 0, gfx::IndexType::U32);
        ctx.cmd.draw_indexed(dc.index_count, 1, dc.first_index, dc.first_vertex, 0);

        ++m_frame_stats.n_draws;
        m_frame_stats.n_primitives += static_cast<u32>(dc.index_count / 3);
    }
}

void Renderer::prepare_shadow_pass()
{
    if (!m_shadow_map)
    {
        gfx::ColorFormat const shadow_format = gfx::RHI::get()->get_supported_depth_format({ gfx::ColorFormat::D32Sfloat, m_depth_format });
        m_shadow_map = gfx::RHI::get()->create_image({
            .debug_name = "ShadowMap",
            .width = c_shadow_map_size,
            .height = c_shadow_map_size,
            .format = shadow_format,
            .usage = gfx::ImageUsageFlagBits::DepthStencilAttachment | gfx::ImageUsageFlagBits::Sampled,
            .array_layers = MAX_CASCADES,
        });
        ASSERTMSG(m_shadow_map, "Failed to create the shadowmap texture");

        m_shadow_targets = {};
        m_shadow_targets.color_count = 0;
        m_shadow_targets.depth = m_shadow_map->get_format();
        m_shadow_targets.sample_count = 1;
    }
}

void Renderer::begin_frame(RenderContext& ctx, RenderFrame const& frame)
{
    UNREFERENCED_PARAMETER(ctx);
    JONO_EVENT();

    m_frame_stats = {};
    m_current_frame = &frame;

    // Everything the passes need from the main thread comes from the frame, never from live engine state
    m_viewport_pos = float2(static_cast<f32>(frame.viewport.x), static_cast<f32>(frame.viewport.y));
    m_viewport_width = std::max(frame.viewport.width, 1u);
    m_viewport_height = std::max(frame.viewport.height, 1u);
    m_debug_mode = frame.debug.debug_mode;
    m_shadows_enabled = frame.debug.enable_shadow_rendering;
    m_cascades_enabled = frame.debug.enable_cascade;
    m_shadow_bias = frame.debug.shadow_bias;
    m_outline_draw_width = frame.outline_width;
}

void Renderer::end_frame(RenderContext& ctx)
{
    UNREFERENCED_PARAMETER(ctx);

    // Publish the stats for the debug UI on the main thread
    m_published_draws.store(m_frame_stats.n_draws, std::memory_order_relaxed);
    m_published_primitives.store(m_frame_stats.n_primitives, std::memory_order_relaxed);

    // The frame is released after this (the main thread rebuilds its arena at the next sync)
    m_current_frame = nullptr;
}

Math::Frustum Renderer::get_frustum_world(RenderFrame const& frame, u32 cam) const
{
    ASSERT(cam < frame.cameras.size());
    return Math::Frustum::from_vp(frame.cameras[cam].get_vp());
}

Math::Frustum Renderer::get_cascade_frustum(RenderWorldCamera const& camera, u32 cascade, u32 num_cascades) const
{
    f32 const n = camera.get_near();
    f32 const f = camera.get_far();

    f32 const z0 = n * pow(f / n, static_cast<f32>(cascade) / static_cast<f32>(num_cascades));
    f32 const z1 = n * pow(f / n, static_cast<f32>(cascade + 1) / static_cast<f32>(num_cascades));

    Math::Frustum frustum = Math::Frustum::from_fov(z0, z1, camera.get_horizontal_fov(), camera.get_vertical_fov());

    float4x4 const view = camera.get_view();
    frustum.transform(hlslpp::inverse(view));
    return frustum;
}

void Renderer::draw_shadow_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "Shadows");

    if (!m_shadows_enabled || frame.cameras.empty())
    {
        return;
    }

    if (!m_shadow_map)
    {
        prepare_shadow_pass();
        if (!m_shadow_map)
        {
            return;
        }
    }

    RenderWorldLight const* shadow_light = nullptr;
    for (RenderWorldLight const& light : frame.lights)
    {
        if (light.is_directional() && light.get_casts_shadow())
        {
            shadow_light = &light;
            break;
        }
    }

    if (!shadow_light)
    {
        return;
    }

    ctx.images.require(ctx.cmd, m_shadow_map, gfx::ImageLayout::DepthAttachmentOptimal);

    for (u32 i = 0; i < MAX_CASCADES; ++i)
    {
        gfx::RenderingBeginInfo pass_info{};
        pass_info.width = c_shadow_map_size;
        pass_info.height = c_shadow_map_size;
        pass_info.depth_attachment = gfx::RenderingAttachment{
            .image = m_shadow_map,
            .mip_level = 0,
            .base_layer = i,
            .layer_count = 1,
            .load_op = gfx::LoadOp::Clear,
            .store_op = gfx::StoreOp::Store,
            .clear = { .depth = 1.0f, .stencil = 0 },
        };

        ctx.cmd.begin_render_pass(pass_info);

        if (m_cascades_enabled[i])
        {
            ctx.set_viewport(c_shadow_map_size, c_shadow_map_size);

            CascadeInfo const& cascade = shadow_light->get_cascade(i);
            ViewParams params{};
            params.view = cascade.view;
            params.proj = cascade.proj;
            params.view_position = shadow_light->get_position();
            params.view_direction = shadow_light->get_view_direction().xyz;
            params.reverse_z = false;
            params.pass = static_cast<RenderPass>(static_cast<u32>(RenderPass::ShadowCSM0) + i);
            params.viewport.x = 0.0f;
            params.viewport.y = 0.0f;
            params.viewport.width = static_cast<f32>(c_shadow_map_size);
            params.viewport.height = static_cast<f32>(c_shadow_map_size);
            params.viewport.minDepth = 0.0f;
            params.viewport.maxDepth = 1.0f;
            params.debug_mode = m_debug_mode;

            draw_world(ctx, frame, params);
        }

        ctx.cmd.end_render_pass();
    }
}

void Renderer::draw_z_pre_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "zprepass");

    if (frame.cameras.empty() || !m_depth_target)
    {
        return;
    }

    bool const reverse_z = false;
    bool const resolve_depth = (m_sample_count > 1 && m_depth_copy);

    ctx.images.require(ctx.cmd, m_depth_target, gfx::ImageLayout::DepthAttachmentOptimal);
    if (resolve_depth)
    {
        ctx.images.require(ctx.cmd, m_depth_copy, gfx::ImageLayout::DepthAttachmentOptimal);
    }

    gfx::RenderingBeginInfo pass_info{};
    pass_info.width = m_depth_target->get_width();
    pass_info.height = m_depth_target->get_height();
    pass_info.depth_attachment = gfx::RenderingAttachment{
        .image = m_depth_target,
        .load_op = gfx::LoadOp::Clear,
        .store_op = gfx::StoreOp::Store,
        .clear = { .depth = reverse_z ? 0.0f : 1.0f, .stencil = 0 },
        .resolve_image = resolve_depth ? m_depth_copy : gfx::ImageHandle{},
    };

    ctx.cmd.begin_render_pass(pass_info);
    draw_view(ctx, frame, RenderPass::ZPrePass);
    ctx.cmd.end_render_pass();
}

void Renderer::draw_opaque_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "opaque");

    if (frame.cameras.empty() || !m_hdr_target || !m_depth_target)
    {
        return;
    }

    copy_depth(ctx);
    dispatch_forward_plus_cull(ctx, frame);

    bool const resolve_msaa = (m_sample_count > 1 && m_hdr_resolved);

    ctx.images.require(ctx.cmd, {
        { &m_hdr_target, gfx::ImageLayout::ColorAttachmentOptimal },
        { &m_depth_target, gfx::ImageLayout::DepthAttachmentOptimal },
    });
    if (m_shadow_map)
    {
        ctx.images.require(ctx.cmd, m_shadow_map, gfx::ImageLayout::ShaderReadOnlyOptimal);
    }
    if (resolve_msaa)
    {
        ctx.images.require(ctx.cmd, m_hdr_resolved, gfx::ImageLayout::ColorAttachmentOptimal);
    }

    gfx::RenderingBeginInfo pass_info{};
    pass_info.width = m_hdr_target->get_width();
    pass_info.height = m_hdr_target->get_height();
    pass_info.color_attachments = {
        gfx::RenderingAttachment{
            .image = m_hdr_target,
            .load_op = gfx::LoadOp::Clear,
            .store_op = gfx::StoreOp::Store,
            .clear = { .color = { 0.05f, 0.05f, 0.05f, 1.0f } },
            .resolve_image = resolve_msaa ? m_hdr_resolved : gfx::ImageHandle{},
        }
    };
    pass_info.depth_attachment = gfx::RenderingAttachment{
        .image = m_depth_target,
        .load_op = gfx::LoadOp::Load,
        .store_op = gfx::StoreOp::Store,
    };

    ctx.cmd.begin_render_pass(pass_info);
    draw_view(ctx, frame, RenderPass::Opaque);
    ctx.cmd.end_render_pass();
}

void Renderer::draw_debug_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "DebugDraw");

    if (frame.cameras.empty() || frame.overlays.empty() || !m_hdr_target || !m_depth_target)
    {
        return;
    }

    bool const resolve_msaa = (m_sample_count > 1 && m_hdr_resolved);

    ctx.images.require(ctx.cmd, {
        { &m_hdr_target, gfx::ImageLayout::ColorAttachmentOptimal },
        { &m_depth_target, gfx::ImageLayout::DepthAttachmentOptimal },
    });
    if (resolve_msaa)
    {
        ctx.images.require(ctx.cmd, m_hdr_resolved, gfx::ImageLayout::ColorAttachmentOptimal);
    }

    gfx::RenderingBeginInfo pass_info{};
    pass_info.width = m_hdr_target->get_width();
    pass_info.height = m_hdr_target->get_height();
    pass_info.color_attachments = {
        gfx::RenderingAttachment{
            .image = m_hdr_target,
            .load_op = gfx::LoadOp::Load,
            .store_op = gfx::StoreOp::Store,
            .resolve_image = resolve_msaa ? m_hdr_resolved : gfx::ImageHandle{},
        }
    };
    pass_info.depth_attachment = gfx::RenderingAttachment{
        .image = m_depth_target,
        .load_op = gfx::LoadOp::Load,
        .store_op = gfx::StoreOp::Store,
    };

    ctx.cmd.begin_render_pass(pass_info);
    ctx.set_viewport(0.0f, 0.0f, static_cast<f32>(m_viewport_width), static_cast<f32>(m_viewport_height));
    for (IOverlay* overlay : frame.overlays)
    {
        if (overlay)
        {
            overlay->render_3d(ctx);
        }
    }
    ctx.cmd.end_render_pass();
}

void Renderer::draw_post(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "Post");

    if (!m_sdr_target)
    {
        return;
    }

    if (!m_post_vx_shader)
    {
        m_post_vx_shader = ShaderCache::instance()->find_or_create(ShaderCreateParams::vertex_shader("Source/Engine/shaders/DefaultPost.vx.slang"));
        m_fullscreen_vs = m_post_vx_shader;
    }
    if (!m_post_px_shader)
    {
        m_post_px_shader = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/DefaultPost.px.slang"));
    }

    bool const can_tonemap = !frame.cameras.empty()
        && m_hdr_target
        && m_post_vx_shader
        && m_post_px_shader
        && m_post_vx_shader->is_valid()
        && m_post_px_shader->is_valid();

    if (!can_tonemap)
    {
        // Fallback when no camera is active or post shaders are not ready: clear SDR target for ImGui.
        ctx.images.require(ctx.cmd, m_sdr_target, gfx::ImageLayout::ColorAttachmentOptimal);

        gfx::RenderingBeginInfo pass_info{};
        pass_info.width = m_sdr_target->get_width();
        pass_info.height = m_sdr_target->get_height();
        pass_info.color_attachments = {
            gfx::RenderingAttachment{
                .image = m_sdr_target,
                .load_op = gfx::LoadOp::Clear,
                .store_op = gfx::StoreOp::Store,
                .clear = { .color = { 0.08f, 0.12f, 0.18f, 1.0f } },
            }
        };
        ctx.cmd.begin_render_pass(pass_info);
        ctx.cmd.end_render_pass();

        ctx.images.require(ctx.cmd, m_sdr_target, gfx::ImageLayout::ShaderReadOnlyOptimal);
        return;
    }

    gfx::ImageHandle const& hdr_src = (m_sample_count > 1 && m_hdr_resolved) ? m_hdr_resolved : m_hdr_target;
    ctx.images.require(ctx.cmd, {
        { &hdr_src, gfx::ImageLayout::ShaderReadOnlyOptimal },
        { &m_sdr_target, gfx::ImageLayout::ColorAttachmentOptimal },
    });

    PostCB post_cb{};
    post_cb.viewport_width = static_cast<f32>(m_sdr_target->get_width());
    post_cb.viewport_height = static_cast<f32>(m_sdr_target->get_height());
    m_cb_post->write(post_cb);

    gfx::RenderingBeginInfo pass_info{};
    pass_info.width = m_sdr_target->get_width();
    pass_info.height = m_sdr_target->get_height();
    pass_info.color_attachments = {
        gfx::RenderingAttachment{
            .image = m_sdr_target,
            .load_op = gfx::LoadOp::Clear,
            .store_op = gfx::StoreOp::Store,
            .clear = { .color = { 0.08f, 0.12f, 0.18f, 1.0f } },
        }
    };
    ctx.cmd.begin_render_pass(pass_info);

    ctx.set_viewport(m_sdr_target->get_width(), m_sdr_target->get_height());
    ctx.bindings.clear();
    m_cb_post->bind(ctx.bindings, 0);
    ctx.bindings.srv(0, hdr_src);
    ctx.bindings.sampler(0, m_device->get_sampler(GpuDevice::Sampler::MinMagMipLinear));
    ctx.bindings.sampler(1, m_device->get_sampler(GpuDevice::Sampler::MinMagMipPoint));

    PipelineKey key{};
    key.vs = m_post_vx_shader->get_handle();
    key.ps = m_post_px_shader->get_handle();
    key.vertex_layout = {};
    key.raster = RasterPreset::CullNone;
    key.depth = DepthPreset::NoDepth;
    key.blend = BlendPreset::Default;
    key.targets = m_sdr_targets;

    gfx::PipelineHandle pipeline = ctx.pipelines.get(key);
    if (pipeline && pipeline->is_valid())
    {
        ctx.cmd.bind(pipeline, {});
        ctx.bindings.flush(ctx.cmd, pipeline);
        ctx.cmd.draw(3, 1, 0, 0);
    }

    if (m_outline_ready)
    {
        draw_outline_composite(ctx);
    }

    ctx.cmd.end_render_pass();

    ctx.images.require(ctx.cmd, m_sdr_target, gfx::ImageLayout::ShaderReadOnlyOptimal);
}

void Renderer::create_object_id_targets(u32 w, u32 h)
{
    gfx::RHI* rhi = gfx::RHI::get();

    // Always non-MSAA: integer targets cannot be resolved, and we only ever read single texels.
    m_object_id_tex = rhi->create_image({
        .debug_name = "ObjectId",
        .width = w,
        .height = h,
        .format = gfx::ColorFormat::R32Uint,
        .usage = gfx::ImageUsageFlagBits::ColorAttachment | gfx::ImageUsageFlagBits::TransferSrc,
        .sample_count = 1,
    });

    // Separate depth buffer: the main depth buffer may be MSAA, which cannot be bound together with a non-MSAA target.
    m_object_id_depth = rhi->create_image({
        .debug_name = "ObjectId Depth",
        .width = w,
        .height = h,
        .format = m_depth_format,
        .usage = gfx::ImageUsageFlagBits::DepthStencilAttachment,
        .sample_count = 1,
    });
}

void Renderer::release_object_id_targets()
{
    if (m_device)
    {
        m_device->frame().defer_release(std::move(m_object_id_tex));
        m_device->frame().defer_release(std::move(m_object_id_depth));
    }
    m_object_id_tex.reset();
    m_object_id_depth.reset();
}

void Renderer::request_pick(PickRequest const& request)
{
    std::lock_guard lock{ m_pick_cs };
    m_pending_pick = request;
}

std::optional<PickResult> Renderer::consume_pick_result()
{
    std::lock_guard lock{ m_pick_cs };
    std::optional<PickResult> result = m_pick_result;
    m_pick_result.reset();
    return result;
}

void Renderer::poll_pick_readbacks(RenderContext& ctx)
{
    u64 const current_frame = ctx.frame.get_frame_number();
    gfx::RHI* rhi = gfx::RHI::get();

    for (u32 i = 0; i < c_pick_readback_count; ++i)
    {
        PickReadback& rb = m_pick_readbacks[(m_pick_write_slot + i) % c_pick_readback_count];
        if (!rb.in_flight)
        {
            continue;
        }
        if (current_frame < rb.submit_frame + g_maxFramesInFlight)
        {
            break;
        }

        rhi->invalidate_mapped_memory(rb.staging, 0, sizeof(u32));
        void const* mapped = rhi->get_mapped_ptr(rb.staging);
        u32 const picked_id = mapped ? *static_cast<u32 const*>(mapped) : RenderWorldInstance::c_invalid_object_id;

        {
            std::lock_guard lock{ m_pick_cs };
            m_pick_result = PickResult{ rb.request_id, picked_id };
        }

        rb.in_flight = false;
        rb.request_id = 0;
        rb.submit_frame = 0;
    }
}

void Renderer::draw_object_id_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "ObjectId");

    poll_pick_readbacks(ctx);

    std::optional<PickRequest> request;
    {
        std::lock_guard lock{ m_pick_cs };
        request = m_pending_pick;
        m_pending_pick.reset();
    }

    if (!request)
    {
        return;
    }

    if (frame.cameras.empty() || !m_object_id_tex || !m_object_id_depth
        || request->x >= m_viewport_width || request->y >= m_viewport_height
        || request->x >= m_object_id_tex->get_width() || request->y >= m_object_id_tex->get_height())
    {
        std::lock_guard lock{ m_pick_cs };
        m_pick_result = PickResult{ request->request_id, RenderWorldInstance::c_invalid_object_id };
        return;
    }

    PickReadback& rb = m_pick_readbacks[m_pick_write_slot];
    if (rb.in_flight)
    {
        std::lock_guard lock{ m_pick_cs };
        if (!m_pending_pick)
        {
            m_pending_pick = request;
        }
        return;
    }

    if (!m_object_id_ps)
    {
        m_object_id_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/ObjectId.px.slang"));
    }
    if (!m_object_id_ps || !m_object_id_ps->is_valid())
    {
        std::lock_guard lock{ m_pick_cs };
        m_pick_result = PickResult{ request->request_id, RenderWorldInstance::c_invalid_object_id };
        return;
    }

    ctx.images.require(ctx.cmd, {
        { &m_object_id_tex, gfx::ImageLayout::ColorAttachmentOptimal },
        { &m_object_id_depth, gfx::ImageLayout::DepthAttachmentOptimal },
    });

    gfx::RenderingBeginInfo pass_info{};
    pass_info.width = m_object_id_tex->get_width();
    pass_info.height = m_object_id_tex->get_height();
    pass_info.color_attachments = {
        gfx::RenderingAttachment{
            .image = m_object_id_tex,
            .load_op = gfx::LoadOp::Clear,
            .store_op = gfx::StoreOp::Store,
            .clear = { .color_u32 = { 0, 0, 0, 0 } },
        }
    };
    pass_info.depth_attachment = gfx::RenderingAttachment{
        .image = m_object_id_depth,
        .load_op = gfx::LoadOp::Clear,
        .store_op = gfx::StoreOp::Store,
        .clear = { .depth = 1.0f, .stencil = 0 },
    };

    ctx.cmd.begin_render_pass(pass_info);
    draw_view(ctx, frame, RenderPass::ObjectId);
    ctx.cmd.end_render_pass();

    ctx.images.require(ctx.cmd, m_object_id_tex, gfx::ImageLayout::TransferSrcOptimal);
    ctx.cmd.copy_image_to_buffer(
        m_object_id_tex,
        0,
        0,
        gfx::Offset3D{ static_cast<s32>(request->x), static_cast<s32>(request->y), 0 },
        gfx::Extent3D{ 1, 1, 1 },
        rb.staging,
        0);
    ctx.cmd.buffer_barrier(
        rb.staging,
        gfx::PipelineStageBits::AllTransfer,
        gfx::AccessBits::TransferWrite,
        gfx::PipelineStageBits::Host,
        gfx::AccessBits::HostRead);

    rb.request_id = request->request_id;
    rb.submit_frame = ctx.frame.get_frame_number();
    rb.in_flight = true;
    m_pick_write_slot = (m_pick_write_slot + 1) % c_pick_readback_count;
}

void Renderer::create_outline_targets(u32 w, u32 h)
{
    gfx::RHI* rhi = gfx::RHI::get();

    // The mask shares m_depth_target, so it needs the same sample count as the main target.
    m_outline_mask = rhi->create_image({
        .debug_name = "Outline Mask",
        .width = w,
        .height = h,
        .format = gfx::ColorFormat::R8G8Unorm,
        .usage = gfx::ImageUsageFlagBits::ColorAttachment | gfx::ImageUsageFlagBits::Sampled,
        .sample_count = m_sample_count,
    });

    if (m_sample_count > 1)
    {
        // The full-screen passes read single texels, so resolve the MSAA mask into a plain texture first.
        m_outline_mask_resolved = rhi->create_image({
            .debug_name = "Outline Mask Resolved",
            .width = w,
            .height = h,
            .format = gfx::ColorFormat::R8G8Unorm,
            .usage = gfx::ImageUsageFlagBits::ColorAttachment | gfx::ImageUsageFlagBits::Sampled,
            .sample_count = 1,
        });
    }

    for (u32 i = 0; i < m_outline_jfa_tex.size(); ++i)
    {
        std::string const name = fmt::format("Outline JFA {}", i);
        m_outline_jfa_tex[i] = rhi->create_image({
            .debug_name = name,
            .width = w,
            .height = h,
            .format = gfx::ColorFormat::R16G16Uint,
            .usage = gfx::ImageUsageFlagBits::ColorAttachment | gfx::ImageUsageFlagBits::Sampled,
            .sample_count = 1,
        });
    }
}

void Renderer::release_outline_targets()
{
    m_outline_ready = false;

    if (m_device)
    {
        m_device->frame().defer_release(std::move(m_outline_mask_resolved));
        m_device->frame().defer_release(std::move(m_outline_mask));
        for (gfx::ImageHandle& tex : m_outline_jfa_tex)
        {
            m_device->frame().defer_release(std::move(tex));
        }
    }
    m_outline_mask_resolved.reset();
    m_outline_mask.reset();
    for (gfx::ImageHandle& tex : m_outline_jfa_tex)
    {
        tex.reset();
    }
}

void Renderer::draw_outline_mask_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "OutlineMask");

    m_outline_ready = false;
    m_outline_draw_object_id = frame.selected_object_id;

    if (m_outline_draw_object_id == RenderWorldInstance::c_invalid_object_id
        || frame.cameras.empty()
        || !m_outline_mask
        || !m_depth_target
        || !m_outline_jfa_tex[0]
        || !m_outline_jfa_tex[1])
    {
        return;
    }

    if (!m_outline_mask_ps)
    {
        m_outline_mask_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineMask.px.slang"));
    }
    if (!m_outline_jfa_init_ps)
    {
        m_outline_jfa_init_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineJfaInit.px.slang"));
    }
    if (!m_outline_jfa_step_ps)
    {
        m_outline_jfa_step_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineJfaStep.px.slang"));
    }
    if (!m_outline_composite_ps)
    {
        m_outline_composite_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineComposite.px.slang"));
    }
    if (!m_fullscreen_vs)
    {
        if (!m_post_vx_shader)
        {
            m_post_vx_shader = ShaderCache::instance()->find_or_create(ShaderCreateParams::vertex_shader("Source/Engine/shaders/DefaultPost.vx.slang"));
        }
        m_fullscreen_vs = m_post_vx_shader;
    }

    if (!m_outline_mask_ps || !m_outline_mask_ps->is_valid()
        || !m_outline_jfa_init_ps || !m_outline_jfa_init_ps->is_valid()
        || !m_outline_jfa_step_ps || !m_outline_jfa_step_ps->is_valid()
        || !m_outline_composite_ps || !m_outline_composite_ps->is_valid()
        || !m_fullscreen_vs || !m_fullscreen_vs->is_valid())
    {
        return;
    }

    bool const resolve_msaa = (m_sample_count > 1 && m_outline_mask_resolved);
    ctx.images.require(ctx.cmd, {
        { &m_outline_mask, gfx::ImageLayout::ColorAttachmentOptimal },
        { &m_depth_target, gfx::ImageLayout::DepthAttachmentOptimal },
    });
    if (resolve_msaa)
    {
        ctx.images.require(ctx.cmd, m_outline_mask_resolved, gfx::ImageLayout::ColorAttachmentOptimal);
    }

    {
        gfx::RenderingBeginInfo pass_info{};
        pass_info.width = m_outline_mask->get_width();
        pass_info.height = m_outline_mask->get_height();
        pass_info.color_attachments = {
            gfx::RenderingAttachment{
                .image = m_outline_mask,
                .load_op = gfx::LoadOp::Clear,
                .store_op = gfx::StoreOp::Store,
                .clear = { .color = { 0.0f, 0.0f, 0.0f, 0.0f } },
                .resolve_image = resolve_msaa ? m_outline_mask_resolved : gfx::ImageHandle{},
            }
        };
        pass_info.depth_attachment = gfx::RenderingAttachment{
            .image = m_depth_target,
            .load_op = gfx::LoadOp::Load,
            .store_op = gfx::StoreOp::Store,
        };

        ctx.cmd.begin_render_pass(pass_info);
        draw_view(ctx, frame, RenderPass::OutlineCoverage);
        draw_view(ctx, frame, RenderPass::OutlineVisible);
        ctx.cmd.end_render_pass();
    }

    gfx::ImageHandle const& mask_src = resolve_msaa ? m_outline_mask_resolved : m_outline_mask;
    ctx.images.require(ctx.cmd, mask_src, gfx::ImageLayout::ShaderReadOnlyOptimal);

    u32 const jfa_w = m_outline_jfa_tex[0]->get_width();
    u32 const jfa_h = m_outline_jfa_tex[0]->get_height();

    auto make_outline_cb = [&](u32 jump_step)
    {
        OutlineCB cb{};
        cb.viewport_width = std::min(m_viewport_width, jfa_w);
        cb.viewport_height = std::min(m_viewport_height, jfa_h);
        cb.jump_step = jump_step;
        cb.width = m_outline_draw_width;
        cb.visible_colour = m_outline_visible_colour;
        cb.occluded_colour = m_outline_occluded_colour;
        return cb;
    };

    {
        ctx.images.require(ctx.cmd, m_outline_jfa_tex[0], gfx::ImageLayout::ColorAttachmentOptimal);

        gfx::RenderingBeginInfo pass_info{};
        pass_info.width = jfa_w;
        pass_info.height = jfa_h;
        pass_info.color_attachments = {
            gfx::RenderingAttachment{
                .image = m_outline_jfa_tex[0],
                .load_op = gfx::LoadOp::DontCare,
                .store_op = gfx::StoreOp::Store,
            }
        };
        ctx.cmd.begin_render_pass(pass_info);
        ctx.set_viewport(jfa_w, jfa_h);

        m_cb_outline->write(make_outline_cb(0));
        ctx.bindings.clear();
        m_cb_outline->bind(ctx.bindings, 0);
        ctx.bindings.srv(0, mask_src);

        PipelineKey key{};
        key.vs = m_fullscreen_vs->get_handle();
        key.ps = m_outline_jfa_init_ps->get_handle();
        key.vertex_layout = {};
        key.raster = RasterPreset::CullNone;
        key.depth = DepthPreset::NoDepth;
        key.blend = BlendPreset::Default;
        key.targets = m_outline_jfa_targets;

        gfx::PipelineHandle pipeline = ctx.pipelines.get(key);
        if (pipeline && pipeline->is_valid())
        {
            ctx.cmd.bind(pipeline, {});
            ctx.bindings.flush(ctx.cmd, pipeline);
            ctx.cmd.draw(3, 1, 0, 0);
        }
        ctx.cmd.end_render_pass();
    }

    u32 const width_px = static_cast<u32>(std::ceil(std::max(m_outline_draw_width, 0.0f)));
    u32 src = 0;
    for (u32 step = std::bit_ceil(width_px + 2u) / 2u; step > 0; step /= 2u)
    {
        u32 const dst = 1u - src;
        ctx.images.require(ctx.cmd, {
            { &m_outline_jfa_tex[src], gfx::ImageLayout::ShaderReadOnlyOptimal },
            { &m_outline_jfa_tex[dst], gfx::ImageLayout::ColorAttachmentOptimal },
        });

        gfx::RenderingBeginInfo pass_info{};
        pass_info.width = jfa_w;
        pass_info.height = jfa_h;
        pass_info.color_attachments = {
            gfx::RenderingAttachment{
                .image = m_outline_jfa_tex[dst],
                .load_op = gfx::LoadOp::DontCare,
                .store_op = gfx::StoreOp::Store,
            }
        };
        ctx.cmd.begin_render_pass(pass_info);
        ctx.set_viewport(jfa_w, jfa_h);

        m_cb_outline->write(make_outline_cb(step));
        ctx.bindings.clear();
        m_cb_outline->bind(ctx.bindings, 0);
        ctx.bindings.srv(0, m_outline_jfa_tex[src]);

        PipelineKey key{};
        key.vs = m_fullscreen_vs->get_handle();
        key.ps = m_outline_jfa_step_ps->get_handle();
        key.vertex_layout = {};
        key.raster = RasterPreset::CullNone;
        key.depth = DepthPreset::NoDepth;
        key.blend = BlendPreset::Default;
        key.targets = m_outline_jfa_targets;

        gfx::PipelineHandle pipeline = ctx.pipelines.get(key);
        if (pipeline && pipeline->is_valid())
        {
            ctx.cmd.bind(pipeline, {});
            ctx.bindings.flush(ctx.cmd, pipeline);
            ctx.cmd.draw(3, 1, 0, 0);
        }
        ctx.cmd.end_render_pass();

        src = dst;
    }

    m_outline_jfa_result = src;
    ctx.images.require(ctx.cmd, m_outline_jfa_tex[m_outline_jfa_result], gfx::ImageLayout::ShaderReadOnlyOptimal);
    m_outline_ready = true;
}

void Renderer::draw_outline_composite(RenderContext& ctx)
{
    if (!m_outline_ready
        || !m_fullscreen_vs || !m_fullscreen_vs->is_valid()
        || !m_outline_composite_ps || !m_outline_composite_ps->is_valid()
        || !m_outline_jfa_tex[m_outline_jfa_result]
        || !m_sdr_target)
    {
        return;
    }

    gfx::ImageHandle const& mask_src = (m_sample_count > 1 && m_outline_mask_resolved) ? m_outline_mask_resolved : m_outline_mask;
    if (!mask_src)
    {
        return;
    }

    u32 const vp_w = std::min(m_viewport_width, m_sdr_target->get_width());
    u32 const vp_h = std::min(m_viewport_height, m_sdr_target->get_height());
    if (vp_w == 0 || vp_h == 0)
    {
        return;
    }

    ctx.set_viewport(vp_w, vp_h);

    OutlineCB cb{};
    cb.viewport_width = vp_w;
    cb.viewport_height = vp_h;
    cb.jump_step = 0;
    cb.width = m_outline_draw_width;
    cb.visible_colour = m_outline_visible_colour;
    cb.occluded_colour = m_outline_occluded_colour;
    m_cb_outline->write(cb);

    ctx.bindings.clear();
    m_cb_outline->bind(ctx.bindings, 0);
    ctx.bindings.srv(0, m_outline_jfa_tex[m_outline_jfa_result]);
    ctx.bindings.srv(1, mask_src);

    PipelineKey key{};
    key.vs = m_fullscreen_vs->get_handle();
    key.ps = m_outline_composite_ps->get_handle();
    key.vertex_layout = {};
    key.raster = RasterPreset::CullNone;
    key.depth = DepthPreset::NoDepth;
    key.blend = BlendPreset::AlphaBlendColourOnly;
    key.targets = m_sdr_targets;

    gfx::PipelineHandle pipeline = ctx.pipelines.get(key);
    if (pipeline && pipeline->is_valid())
    {
        ctx.cmd.bind(pipeline, {});
        ctx.bindings.flush(ctx.cmd, pipeline);
        ctx.cmd.draw(3, 1, 0, 0);
    }
}

void Renderer::copy_depth(RenderContext& ctx)
{
    if (!m_depth_target || !m_depth_copy)
    {
        return;
    }

    if (m_sample_count > 1)
    {
        ctx.images.require(ctx.cmd, m_depth_copy, gfx::ImageLayout::ShaderReadOnlyOptimal);
        return;
    }

    ctx.images.require(ctx.cmd, {
        { &m_depth_target, gfx::ImageLayout::TransferSrcOptimal },
        { &m_depth_copy, gfx::ImageLayout::TransferDstOptimal },
    });
    ctx.cmd.copy_image(m_depth_target, m_depth_copy);
    ctx.images.require(ctx.cmd, m_depth_copy, gfx::ImageLayout::ShaderReadOnlyOptimal);
}

void Renderer::dispatch_forward_plus_cull(RenderContext& ctx, RenderFrame const& frame)
{
    if (frame.cameras.empty() || !m_depth_copy || !m_fplus_cb || !m_light_buffers[ctx.frame_slot])
    {
        return;
    }

    RenderWorldCamera const* camera = frame.get_view_camera();
    if (!camera)
    {
        return;
    }

    if (!m_fplus_cull_shader)
    {
        m_fplus_cull_shader = ShaderCache::instance()->find_or_create(ShaderCreateParams::compute_shader("Source/Engine/shaders/ForwardPlus_Cull.cs.slang"));
    }
    if (!m_fplus_cull_shader)
    {
        return;
    }

    u32 const tiles_x = std::max(1u, (m_viewport_width + FPLUS_TILE_RES - 1u) / FPLUS_TILE_RES);
    u32 const tiles_y = std::max(1u, (m_viewport_height + FPLUS_TILE_RES - 1u) / FPLUS_TILE_RES);
    m_num_tiles_x = tiles_x;
    u32 const total_tiles = tiles_x * tiles_y;

    if (!m_tile_light_index_buffer || !m_per_tile_info_buffer || total_tiles > m_tile_buffer_capacity)
    {
        m_tile_light_index_buffer = GPUStructuredBuffer::create(
            sizeof(u32),
            static_cast<u64>(total_tiles) * FPLUS_MAX_NUM_LIGHTS_PER_TILE,
            false,
            nullptr,
            "ForwardPlusTileLightIndices");
        m_per_tile_info_buffer = GPUStructuredBuffer::create(
            sizeof(u32),
            total_tiles,
            false,
            nullptr,
            "ForwardPlusPerTileInfo");
        m_tile_buffer_capacity = total_tiles;
    }
    if (!m_tile_light_index_buffer || !m_per_tile_info_buffer)
    {
        return;
    }

    PipelineKey key{};
    key.cs = m_fplus_cull_shader->get_handle();
    gfx::PipelineHandle pipeline = ctx.pipelines.get(key);
    if (!pipeline || !pipeline->is_valid())
    {
        return;
    }

    FPlusCB cb{};
    cb.projection_inv = hlslpp::inverse(camera->get_proj());
    cb.view = camera->get_view();
    cb.num_tiles_x = static_cast<s32>(tiles_x);
    cb.num_tiles_y = static_cast<s32>(tiles_y);
    cb.number_of_lights = static_cast<s32>(m_num_lights);
    cb.pad0 = 0;
    m_fplus_cb->write(cb);

    GPU_SCOPED_EVENT(&ctx, "ForwardPlusCull");

    ctx.images.require(ctx.cmd, m_depth_copy, gfx::ImageLayout::ShaderReadOnlyOptimal);

    ctx.bindings.clear();
    m_fplus_cb->bind(ctx.bindings, 0);
    ctx.bindings.srv(0, m_light_buffers[ctx.frame_slot]->get_buffer());
    ctx.bindings.srv(1, m_depth_copy);
    ctx.bindings.uav(0, m_tile_light_index_buffer->get_buffer());
    ctx.bindings.uav(1, m_per_tile_info_buffer->get_buffer());

    ctx.cmd.bind(pipeline, {});
    ctx.bindings.flush(ctx.cmd, pipeline);
    ctx.cmd.dispatch(tiles_x, tiles_y, 1);

    ctx.cmd.buffer_barrier(
        m_tile_light_index_buffer->get_buffer(),
        gfx::PipelineStageBits::ComputeShader,
        gfx::AccessBits::ShaderStorageWrite,
        gfx::PipelineStageBits::FragmentShader,
        gfx::AccessBits::ShaderStorageRead);
    ctx.cmd.buffer_barrier(
        m_per_tile_info_buffer->get_buffer(),
        gfx::PipelineStageBits::ComputeShader,
        gfx::AccessBits::ShaderStorageWrite,
        gfx::PipelineStageBits::FragmentShader,
        gfx::AccessBits::ShaderStorageRead);
}

} // namespace Graphics
