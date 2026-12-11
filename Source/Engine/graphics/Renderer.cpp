#include "engine.pch.h"
#include "Renderer.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <backends/imgui_impl_dx11.h>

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

#include <bit>

#include "shaders/CommonShared.h"
#include "graphics/StructuredBuffer.h"

namespace Graphics
{
using Helpers::safe_release;

static f32 s_box_size = 15.0f;

void Renderer::init(RenderInterface* render_interface, EngineCfg const& settings, GameCfg const& game_settings, Cli::CommandLine const& cmdline)
{
    UNREFERENCED_PARAMETER(cmdline);
    MEMORY_TAG(MemoryCategory::Graphics);

    m_visibility = std::make_unique<class VisibilityManager>();

    m_frame_stats = {};

    m_msaa = settings.msaa;
    m_engine_settings = settings;
    m_game_settings = game_settings;

    m_ri = render_interface;
    ASSERT(m_ri);
    m_device = m_ri->get_dx11_device();

    m_debug_tool = std::make_unique<RendererDebugTool>(this);
    GameEngine::instance()->get_overlay_manager()->register_overlay(m_debug_tool.get());

    m_cb_global = ConstantBuffer::create(m_ri, sizeof(GlobalCB), true, BufferUsage::Dynamic, nullptr);
    m_cb_model = ConstantBuffer::create(m_ri, sizeof(ModelCB), true, BufferUsage::Dynamic, nullptr);
    m_cb_debug = ConstantBuffer::create(m_ri, sizeof(DebugCB), true, BufferUsage::Dynamic, nullptr);
    m_cb_post = ConstantBuffer::create(m_ri, sizeof(PostCB), true, BufferUsage::Dynamic, nullptr);
    m_cb_outline = ConstantBuffer::create(m_ri, sizeof(OutlineCB), true, BufferUsage::Dynamic, nullptr);

    // 1x1 staging textures used to read back the object id under the cursor without stalling.
    // Independent of the window size, so they live as long as the renderer.
    {
        auto staging_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R32_UINT, 1, 1, 1, 1, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
        for (u32 i = 0; i < c_pick_readback_count; ++i)
        {
            m_pick_readbacks[i] = {};
            m_pick_readbacks[i].staging = m_ri->create_texture(staging_desc, nullptr, fmt::format("ObjectId Readback {}", i));
        }
    }

    // Setup Light buffer
    {
        m_light_buffer = GPUStructuredBuffer::create(m_ri, sizeof(ProcessedLight), c_max_lights, true, BufferUsage::Dynamic);
    }

    // Create our cubemap

    // #TODO: Enable after re-creating the cubemap files
#if 0
	std::array<std::string_view, 6> faces = {
		"Resources/skybox/right.jpg",
		"Resources/skybox/left.jpg",
		"Resources/skybox/top.jpg",
		"Resources/skybox/bottom.jpg",
		"Resources/skybox/back.jpg",
		"Resources/skybox/front.jpg"
	};

	std::array<ComPtr<ID3D11Texture2D>, 6> intermediate{};

	int width = 0, height = 0;
	int mip_levels = 1;
	for (size_t i = 0; i < faces.size(); ++i)
	{
		int nr_channels;
		stbi_uc* data = stbi_load(faces[i].data(), &width, &height, &nr_channels, 4);

		CD3D11_TEXTURE2D_DESC desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 1,0);
		desc.ArraySize = 1;
		desc.MipLevels = 1;
		D3D11_SUBRESOURCE_DATA subresource{};
		subresource.pSysMem = data; 
		subresource.SysMemPitch = width * sizeof(stbi_uc) * 4;
		ComPtr<ID3D11Texture2D> tex{};
		ENSURE_HR(m_device->CreateTexture2D(&desc, &subresource, tex.GetAddressOf()));


		intermediate[i] = tex;

		stbi_image_free(data);
	}
	int tmp = width;
	while (tmp > 4)
	{
		tmp = tmp >> 1;
		++mip_levels;
	}

	ComPtr<ID3D11Texture2D> cubemap{};
	CD3D11_TEXTURE2D_DESC cubemap_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 6, mip_levels);
	cubemap_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	cubemap_desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE | D3D11_RESOURCE_MISC_GENERATE_MIPS;
	ENSURE_HR(m_device->CreateTexture2D(&cubemap_desc, nullptr, &cubemap));

	for (size_t i = 0; i < faces.size(); ++i)
	{
		_device_ctx->CopySubresourceRegion(cubemap.Get(), D3D11CalcSubresource(0, (UINT)i, mip_levels), 0, 0, 0, intermediate[i].Get(), D3D11CalcSubresource(0, 0, mip_levels), nullptr);
	}
	m_cubemap = cubemap;
	D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
	srv_desc.TextureCube.MipLevels = mip_levels;
	srv_desc.TextureCube.MostDetailedMip = 0;
	srv_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
	ENSURE_HR(m_device->CreateShaderResourceView(m_cubemap.Get(), &srv_desc, m_cubemap_srv.GetAddressOf()));
	_device_ctx->GenerateMips(m_cubemap_srv.Get());
#endif
}

void Renderer::init_for_window(SDL_Window* window)
{
    MEMORY_TAG(MemoryCategory::Graphics);

    assert(!m_window);
    m_window = window;
    int window_width = 0;
    int window_height = 0;
    SDL_GetWindowSize(window, &window_width, &window_height);
    m_drawable_area_width = static_cast<u32>(window_width);
    m_drawable_area_height = static_cast<u32>(window_height);

    {
        // Initially start out with the window as our viewport. This will most likely get
        // resized when ImGui creates our viewport control
        m_viewport_pos = { 0, 0 };
        m_viewport_width = m_drawable_area_width;
        m_viewport_height = m_drawable_area_height;

        resize_swapchain(m_viewport_width, m_viewport_height);
    }

    if (m_d2d_rt)
    {
        // set alias mode
        m_d2d_rt->SetAntialiasMode(m_d2d_aa_mode);

        // Create a brush.
        m_d2d_rt->CreateSolidColorBrush(static_cast<D2D1::ColorF>(D2D1::ColorF::Black), &m_color_brush);
    }
}

void Renderer::deinit()
{
    MEMORY_TAG(MemoryCategory::Graphics);

    GameEngine::instance()->get_overlay_manager()->unregister_overlay(m_debug_tool.get());

    get_ri()->flush();

    release_frame_resources();
    release_device_resources();

    m_ri->release_resource(m_shadow_rs);
    m_ri->release_resource(m_shadow_rs_double_sided);
    m_shadow_rs_settings.reset();

    for (PickReadback& readback : m_pick_readbacks)
    {
        m_ri->release_resource(readback.staging);
        readback = {};
    }
}

void Renderer::release_device_resources()
{
    safe_release(m_color_brush);
    safe_release(m_dwrite_factory);
    safe_release(m_d2d_factory);
}

void Renderer::release_frame_resources()
{
    // Release all the MSAA copies
    // #TODO: Release all resources created in renderer using RI
    m_ri->release_resource(m_non_msaa_output_tex);
    m_ri->release_resource(m_non_msaa_output_tex_copy);
    m_ri->release_resource(m_non_msaa_output_srv);
    m_ri->release_resource(m_non_msaa_output_srv_copy);
    m_ri->release_resource(m_non_msaa_output_rtv);

    safe_release(m_d2d_rt);

    if (m_frame_latency_waitable)
    {
        ::CloseHandle(m_frame_latency_waitable);
        m_frame_latency_waitable = nullptr;
    }
    m_ri->release_resource(m_swapchain);
    m_ri->release_resource(m_swapchain_rtv);
    m_ri->release_resource(m_swapchain_srv);

    m_output_texture = {};

    m_ri->release_resource(m_output_depth);
    m_ri->release_resource(m_output_depth_copy);
    m_ri->release_resource(m_output_depth_srv);
    m_ri->release_resource(m_output_depth_srv_copy);

    m_ri->release_resource(m_output_dsv);

    release_object_id_targets();
    release_outline_targets();
}

void Renderer::set_max_frame_latency(u32 latency)
{
    m_max_frame_latency = std::clamp<u32>(latency, 1, 16);
    if (m_frame_latency_waitable && !get_ri()->set_maximum_frame_latency(m_swapchain, m_max_frame_latency))
    {
        LOG_WARNING(Graphics, "SetMaximumFrameLatency({}) failed", m_max_frame_latency);
    }
}

void Renderer::wait_for_frame_latency()
{
    if (m_frame_latency_waitable)
    {
        JONO_EVENT("WaitFrameLatency");
        // 1 s timeout: never hang the main thread if the swapchain stops signalling (device removed, minimised window
        // edge cases). Alertable, as DXGI's own samples do.
        ::WaitForSingleObjectEx(m_frame_latency_waitable, 1000, TRUE);
    }
}

void Renderer::resize_swapchain(u32 w, u32 h)
{
    assert(m_window);

    m_drawable_area_width = w;
    m_drawable_area_height = h;

    LOG_VERBOSE(Graphics, "Resizing swapchain to {}x{}", w, h);
    DXGI_FORMAT swapchain_format = DXGI_FORMAT_R8G8B8A8_UNORM;
    m_swapchain_format = swapchain_format;

    // Create MSAA render target that resolves to non-msaa swapchain
    DXGI_SAMPLE_DESC aa_desc{};
    switch (m_msaa)
    {
        case MSAAMode::Off:
            aa_desc.Count = 1;
            break;
        case MSAAMode::Msaa2x:
            aa_desc.Count = 2;
            break;
        case MSAAMode::Msaa4x:
            aa_desc.Count = 4;
            break;
        default:
            break;
    }

    UINT quality_levels = 0;
    constexpr DXGI_FORMAT c_hdr_format = DXGI_FORMAT_R16G16B16A16_FLOAT;

    m_device->CheckMultisampleQualityLevels(c_hdr_format, aa_desc.Count, &quality_levels);
    aa_desc.Quality = (m_msaa != MSAAMode::Off) ? quality_levels - 1 : 0;
    m_aa_desc = aa_desc;

    // Release the textures before re-creating the swapchain
    if (m_swapchain)
    {
        release_frame_resources();
    }

    // Create the 3D HDR output target and non-MSAA resolved/display targets
    {
        auto hdr_desc = CD3D11_TEXTURE2D_DESC(
            c_hdr_format,
            w,
            h,
            1,
            1,
            D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
            D3D11_USAGE_DEFAULT, 0, aa_desc.Count, aa_desc.Quality);

        m_output_texture.create(hdr_desc, true, true, false);

        // Non-MSAA resolved HDR copy sampled by the post-processing pass
        hdr_desc.SampleDesc.Count = 1;
        hdr_desc.SampleDesc.Quality = 0;

        std::string debug_name = "non msaa output copy";
        m_non_msaa_output_tex_copy = m_ri->create_texture(hdr_desc, nullptr, debug_name);
        m_non_msaa_output_srv_copy = m_ri->create_shader_resource_view(m_non_msaa_output_tex_copy, debug_name);

        // Final tone-mapped sRGB-encoded SDR texture displayed by ImGui (UNORM so ImGui samples sRGB bytes as-is)
        auto sdr_desc = CD3D11_TEXTURE2D_DESC(
            DXGI_FORMAT_R8G8B8A8_UNORM,
            w,
            h,
            1,
            1,
            D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
            D3D11_USAGE_DEFAULT, 0, 1, 0);

        debug_name = "non msaa output";
        m_non_msaa_output_tex = m_ri->create_texture(sdr_desc, nullptr, debug_name);
        m_non_msaa_output_srv = m_ri->create_shader_resource_view(m_non_msaa_output_tex, debug_name);
        m_non_msaa_output_rtv = m_ri->create_render_target_view(m_non_msaa_output_tex, debug_name);
    }

    // Create the 3D depth target
    auto depth_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R16_TYPELESS, w, h, 1, 1, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, aa_desc.Count, aa_desc.Quality);
    m_output_depth = m_ri->create_texture(depth_desc, nullptr, "Main Depth");
    m_output_depth_copy = m_ri->create_texture(depth_desc, nullptr, "Main Depth (COPY)");

    auto view_dim = D3D11_DSV_DIMENSION_TEXTURE2D;
    auto srv_view_dim = D3D11_SRV_DIMENSION_TEXTURE2D;
    if (m_msaa != MSAAMode::Off)
    {
        view_dim = D3D11_DSV_DIMENSION_TEXTURE2DMS;
        srv_view_dim = D3D11_SRV_DIMENSION_TEXTURE2DMS;
    }

    ID3D11Texture2D* depth = m_ri->get_raw_texture_2d(m_output_depth);
    auto dsv_desc = CD3D11_DEPTH_STENCIL_VIEW_DESC(depth, view_dim, DXGI_FORMAT_D16_UNORM);
    m_output_dsv = m_ri->create_depth_stencil_view(m_output_depth, dsv_desc, "Renderer::Output Depth");

    auto srv_desc = CD3D11_SHADER_RESOURCE_VIEW_DESC(depth, srv_view_dim, DXGI_FORMAT_R16_UNORM);
    m_output_depth_srv = m_ri->create_shader_resource_view(m_output_depth, srv_desc, "Renderer::Output Depth");
    m_output_depth_srv_copy = m_ri->create_shader_resource_view(m_output_depth_copy, srv_desc, "Renderer::Output Depth(COPY)");

    create_object_id_targets(w, h);
    create_outline_targets(w, h);

    // Either create the swapchain or retrieve the existing description
    DXGI_SWAP_CHAIN_DESC desc{};
    if (m_swapchain)
    {
        // Release swapchain resources before trying to resize
        get_ri()->release_resource(m_swapchain_rtv);
        get_ri()->release_resource(m_swapchain_srv);

        get_ri()->resize_swapchain(m_swapchain, w, h);
    }
    else
    {
        desc.BufferDesc.Width = w;
        desc.BufferDesc.Height = h;
        desc.BufferDesc.Format = swapchain_format;
        desc.BufferDesc.RefreshRate.Numerator = 60;
        desc.BufferDesc.RefreshRate.Denominator = 1;
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT;

        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        if (SDL_GetWindowWMInfo(m_window, &info))
        {
            desc.OutputWindow = info.info.win.window;
        }

        if (m_game_settings.fullscreen_mode == GameCfg::FullScreenMode::Windowed || m_game_settings.fullscreen_mode == GameCfg::FullScreenMode::BorderlessWindowed)
        {
            desc.Windowed = TRUE;
        }
        else
        {
            desc.Windowed = FALSE;
        }
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        // FRAME_LATENCY_WAITABLE_OBJECT: frame latency is now set on the swapchain (not IDXGIDevice1), and the CPU throttles
        // by waiting on m_frame_latency_waitable. ResizeBuffers must keep passing this flag (resize_swapchain reuses desc.Flags).
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        m_swapchain = get_ri()->create_swapchain(desc, "Swapchain");

        // The swapchain lives until deinit (resizes keep it), so the waitable handle is fetched once here.
        m_frame_latency_waitable = get_ri()->get_frame_latency_waitable_object(m_swapchain);
        if (!m_frame_latency_waitable)
        {
            LOG_WARNING(Graphics, "IDXGISwapChain2 unavailable: no frame latency waitable, the CPU will not wait for the swapchain");
        }
        set_max_frame_latency(m_engine_settings.max_frame_latency);
    }

    // Recreate the views
    GraphicsResourceHandle back_buffer = get_ri()->get_swapchain_buffer(m_swapchain, 0);
    assert(back_buffer);
    m_swapchain_rtv = get_ri()->create_render_target_view(back_buffer, "Swapchain RTV");
    m_swapchain_srv = get_ri()->create_shader_resource_view(back_buffer, "Swapchain SRV");
    get_ri()->release_resource(back_buffer);

    // Create the D2D target for 2D rendering
    int display = SDL_GetWindowDisplayIndex(m_window);

    f32 dpi = 0.0f;
    f32 hdpi = 0.0f;
    f32 vdpi = 0.0f;
    SDL_GetDisplayDPI(display, &dpi, &hdpi, &vdpi);

    D2D1_RENDER_TARGET_PROPERTIES rtp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED), static_cast<FLOAT>(hdpi), static_cast<FLOAT>(vdpi));

    ComPtr<IDXGISurface> surface;
    m_ri->get_raw_resource(m_output_texture.get_resource())->QueryInterface(surface.GetAddressOf());

    if (m_d2d_factory)
    {
        SUCCEEDED(m_d2d_factory->CreateDxgiSurfaceRenderTarget(surface.Get(), rtp, &m_d2d_rt));
        set_debug_name(surface.Get(), "[D2D] Output");

        m_d2d_rt->SetAntialiasMode(m_d2d_aa_mode);
    }

    // Publish the new viewport texture for the main thread's UI. The generation bump comes last (release), so a main thread
    // that reads the new generation (acquire) also sees the new texture. A UI built against an older generation is not
    // rendered (see GraphicsThread::render): its draw data may still point at the texture released above.
    m_published_output_srv.store(m_ri->get_raw_srv(m_non_msaa_output_srv), std::memory_order_relaxed);
    m_target_generation.fetch_add(1, std::memory_order_release);
}

MaterialInstance const* Renderer::InstanceState::get_material(Model const* model, u32 idx) const
{
    if (idx < material_overrides.size() && material_overrides[idx])
    {
        return material_overrides[idx].get();
    }
    return model->get_material(idx);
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
        DebugCB* debug_data = static_cast<DebugCB*>(m_cb_debug->map(ctx));
        debug_data->visualize_mode = frame.debug.debug_mode;
        m_cb_debug->unmap(ctx);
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
    bool has_cameras = frame.cameras.size() > 0;
    if (!has_cameras)
        return;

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
            float4x4 light_space = directional_light->get_view();
            float3 direction = hlslpp::normalize(directional_light->get_view_direction().xyz);

            std::array<CascadeInfo, MAX_CASCADES> matrices{};
            for (u32 i = 0; i < MAX_CASCADES; ++i)
            {
                Math::Frustum box_light = get_cascade_frustum(frame.cameras[0], i, MAX_CASCADES);

                // Transform to light view space
                box_light.transform(light_space);

                // Calculate the extents(in light space)
                float4 min_extents = box_light.m_corners[0];
                float4 max_extents = box_light.m_corners[0];

                for (u32 j = 1; j < box_light.m_corners.size(); ++j)
                {
                    float4 pos_light = box_light.m_corners[j];
                    min_extents = hlslpp::min(pos_light, min_extents);
                    max_extents = hlslpp::max(pos_light, max_extents);
                }

                float3 center = ((min_extents + max_extents) / 2.0f).xyz;
                float3 extents = ((max_extents - min_extents) / 2.0f).xyz;

                using namespace DirectX;
                XMFLOAT3 xm_center;
                XMFLOAT3 xm_extents;
                hlslpp::store(center, reinterpret_cast<f32*>(&xm_center));
                hlslpp::store(extents, reinterpret_cast<f32*>(&xm_extents));
                auto box = DirectX::BoundingBox(xm_center, xm_extents);

                f32 z_range = max_extents.z - min_extents.z;
                f32 z_pullback = std::max(z_range * 5.0f, 100.0f);

                center = hlslpp::mul(float4(center, 1.0f), hlslpp::inverse(light_space)).xyz;
                float3 new_center = center - direction * z_pullback;
                float4x4 new_projection = float4x4::orthographic(hlslpp::projection(hlslpp::frustum(-box.Extents.x, box.Extents.x, -box.Extents.y, box.Extents.y, 0.0f, z_pullback + z_range * 0.5f), hlslpp::zclip::zero));
                float4x4 new_view = float4x4::look_at(new_center, center, float3{ 0.0f, 1.0f, 0.0f });

                // The ortho projection maps 2 * extents onto c_shadow_map_size texels
                f32 texel_world_size = 2.0f * std::max(box.Extents.x, box.Extents.y) / static_cast<f32>(c_shadow_map_size);

                matrices[i] = { center, new_view, new_projection, hlslpp::mul(new_view, new_projection), texel_world_size };
            }

            directional_light->update_cascades(matrices);
        }
    }

    // Register our visible instances and calculate visibilities for main view?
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
    // 1. CPU frustum culling
    // 2. F+ tiled culling

    // 1. CPU Frustum culling
    {
        // Collect all local lights and update our light buffer
        ScopedBufferAccess access{ ctx, m_light_buffer.get() };
        ProcessedLight* light_data = static_cast<ProcessedLight*>(access.get_ptr());
        u32 n_lights = 0;
        u32 n_directional_lights = 0;
        for (RenderWorldLight const& light : frame.lights)
        {
            if (!light.is_directional())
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
            else
            {
                ++n_directional_lights;
            }
        }
        m_num_lights = n_lights;
        m_num_directional_lights = n_directional_lights;
    }

    // 2. F+ GPU Tiled culling
    {
        constexpr u32 c_tile_res = FPLUS_TILE_RES;
        f32 width = static_cast<f32>(frame.window_size.x);
        f32 height = static_cast<f32>(frame.window_size.y);

        u32 tiles_x = static_cast<u32>(ceilf(width / c_tile_res));
        u32 tiles_y = static_cast<u32>(ceilf(height / c_tile_res));

        m_num_tiles_x = tiles_x;

        struct FPlusCB
        {
            Shaders::float4x4 proj_inv;
            Shaders::float4x4 view;

            int num_tiles_x;
            int num_tiles_y;
            int number_of_lights;
        };

        // #TODO: Resize buffers to match screen size
        if (!m_per_tile_info_buffer)
        {
            m_per_tile_info_buffer = GPUStructuredBuffer::create(m_ri, sizeof(u32), tiles_x * tiles_y, false, BufferUsage::Default);
            m_tile_light_index_buffer = GPUStructuredBuffer::create(m_ri, sizeof(u32), tiles_x * tiles_y * FPLUS_MAX_NUM_LIGHTS_PER_TILE, false, BufferUsage::Default);

            ShaderCreateParams cs_params = ShaderCreateParams::compute_shader("Source/Engine/shaders/ForwardPlus_Cull.hlsl");
            cs_params.params.flags = ShaderCompiler::CompilerFlags::CompileDebug;
            m_fplus_cull_shader = ShaderCache::instance()->find_or_create(cs_params);

            m_fplus_cb = ConstantBuffer::create(get_ri(), sizeof(FPlusCB), true, BufferUsage::Dynamic);
        }

        RenderWorldCamera const* camera = &frame.cameras[0];

        // Update CB
        {
            ScopedBufferAccess fplus_cb_lock = ScopedBufferAccess(ctx, m_fplus_cb.get());
            FPlusCB& cb = *static_cast<FPlusCB*>(fplus_cb_lock.get_ptr());
            cb.num_tiles_x = tiles_x;
            cb.num_tiles_y = tiles_y;
            cb.number_of_lights = m_num_lights;

            cb.view = camera->get_view();
            cb.proj_inv = hlslpp::inverse(camera->get_proj());
        }

        ctx.set_target(GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid());

        ComputeItem item{};
        item.srvs = {
            m_light_buffer->get_srv(),
            m_output_depth_srv
        };
        item.uavs = {
            m_tile_light_index_buffer->get_uav(),
            m_per_tile_info_buffer->get_uav()
        };
        item.cbs = {
            m_fplus_cb->get_buffer()
        };
        item.shader = m_fplus_cull_shader->as<ID3D11ComputeShader>().Get();
        item.dispatch_x = tiles_x;
        item.dispatch_y = tiles_y;
        ctx.execute_compute_item(item);
    }
}

void Renderer::draw_view(RenderContext& ctx, RenderFrame const& frame, RenderPass pass)
{
    GPU_SCOPED_EVENT(&ctx, "Renderer::render_view");

    // Setup global constant buffer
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
    params.pass = pass;

    // For the world we always render from the top left corner
    params.viewport.x = 0.0f;
    params.viewport.y = 0.0f;
    params.viewport.width = static_cast<f32>(m_viewport_width);
    params.viewport.height = static_cast<f32>(m_viewport_height);
    params.viewport.min_z = 0.0f;
    params.viewport.max_z = 1.0f;

    draw_world(ctx, frame, params);
}

void Renderer::draw_world(RenderContext& ctx, RenderFrame const& frame, ViewParams const& params)
{
    std::string pass_name = render_pass_to_string(params.pass);
    GPU_SCOPED_EVENT(&ctx, pass_name.c_str());

    // Setup some defaults. At the moment these are applied for each pass. However
    // ideally we would be able to have more detailed logic here to decided based on pass and mesh/material
    {
        DepthStencilState depth_stencil_state = DepthStencilState::Equal;
        BlendState blend_state = BlendState::Default;
        // The object id pass has its own depth buffer (no z-prepass), so it depth tests like the z-prepass does.
        if (params.pass == RenderPass::ZPrePass || params.pass == RenderPass::ObjectId || is_shadow_pass(params.pass))
        {
            depth_stencil_state = DepthStencilState::LessEqual;
        }
        else if (params.pass == RenderPass::OutlineCoverage)
        {
            // Everything the selected object covers, even behind other geometry -> mask.r
            depth_stencil_state = DepthStencilState::NoDepth;
            blend_state = BlendState::WriteRed;
        }
        else if (params.pass == RenderPass::OutlineVisible)
        {
            // Only the unoccluded part, tested against the scene depth without changing it -> mask.g
            depth_stencil_state = DepthStencilState::LessEqualReadOnly;
            blend_state = BlendState::WriteGreen;
        }

        std::array<GraphicsResourceHandle, 4> samplers = {
            Graphics::get_sampler_state(SamplerState::MinMagMipLinear),
            Graphics::get_sampler_state(SamplerState::MinMagMipPoint),
            Graphics::get_sampler_state(SamplerState::MinMagMipLinearClamp),
            Graphics::get_sampler_state(SamplerState::MinMagMipPointClamp)
        };
        ctx.set_samplers(ShaderStage::Pixel, 0, samplers);

        ctx.set_depth_stencil_state(Graphics::get_depth_stencil_state(depth_stencil_state), 0);
        // Shadow passes re-bind their biased state per draw call, after the material (see the draw loop below)
        ctx.set_rasterizer_state(Graphics::get_rasterizer_state(RasterizerState::CullBack));
        ctx.set_blend_state(Graphics::get_blend_state(blend_state), {}, 0xffffffff);
        ctx.set_viewports({ params.viewport });
    }

    GlobalCB* global = static_cast<GlobalCB*>(m_cb_global->map(ctx));
    global->ambient.ambient = float4(0.02f, 0.02f, 0.02f, 1.0f);

    global->proj = params.proj;
    global->view = params.view;
    global->inv_view = hlslpp::inverse(params.view);
    global->inv_proj = hlslpp::inverse(params.proj);
    global->inv_view_projection = hlslpp::inverse(hlslpp::mul(params.view, params.proj));
    global->view_direction = float4(params.view_direction.xyz, 0.0f);

    global->view_pos = float4(params.view_position, 1.0f);
    global->vp.vp_top_x = params.viewport.x;
    global->vp.vp_top_y = params.viewport.y;
    global->vp.vp_half_width = params.viewport.width / 2.0f;
    global->vp.vp_half_height = params.viewport.height / 2.0f;

    global->num_directional_lights = std::min<u32>(u32(m_num_directional_lights), MAX_DIRECTIONAL_LIGHTS);
    global->num_lights = m_num_lights;
    global->num_tiles_x = m_num_tiles_x;

    // Process all the lights
    u32 dir_light_idx = 0;
    for (RenderWorldLight const& light : frame.lights)
    {
        if (light.is_directional() && dir_light_idx < MAX_DIRECTIONAL_LIGHTS)
        {
            DirectionalLightInfo* info = global->lights + dir_light_idx++;
            info->direction = float4(light.get_view_direction().xyz, 0.0f);
            info->colour = float4(light.get_colour(), 1.0f);

            // Each directional light could have N cascades so we need to store orthographic projects for each light
            info->light_space = float4x4::identity();

            if (m_shadows_enabled)
            {
                info->num_cascades = MAX_CASCADES;
                info->shadow_normal_offset = m_shadow_bias.normal_offset;
                for (int j = 0; j < MAX_CASCADES; ++j)
                {
                    f32 n = frame.cameras[0].get_near();
                    f32 f = frame.cameras[0].get_far();

                    f32 z1 = n * pow(f / n, static_cast<f32>(j + 1) / static_cast<f32>(MAX_CASCADES));
                    info->cascade_distance[j] = float4(z1, light.get_cascade(j).texel_world_size, 0.0f, 0.0f);
                    info->cascade[j] = light.get_cascade(j).vp;
                }
            }
            else
            {
                info->num_cascades = 0;
                info->shadow_normal_offset = 0.0f;
                for (int j = 0; j < MAX_CASCADES; ++j)
                {
                    info->cascade_distance[j] = {};
                    info->cascade[j] = {};
                }
            }
        }
    }
    m_cb_global->unmap(ctx);

    float4x4 vp = hlslpp::mul(params.view, params.proj);

    {
        JONO_EVENT("GenerateDrawCalls");

        VisibilityFrustum frustum = VisibilityFrustum::Main;
        if (is_shadow_pass(params.pass))
        {
            u32 cascade_idx = static_cast<u32>(params.pass) - static_cast<u32>(RenderPass::ShadowCSM0);
            frustum = static_cast<VisibilityFrustum>(*VisibilityFrustum::CSM0 + cascade_idx);
        }

        std::vector<u32> const& instances = m_visibility->get_visible_instances(frustum);
        m_draw_calls.reserve(instances.size());
        m_draw_calls.clear();

        // #TODO: Pull this information from visible lists
        for (u32 idx : instances)
        {
            u32 const object_id = frame.instances.object_ids[idx];

            // Outline passes only draw the selected object
            if (is_outline_pass(params.pass) && object_id != m_outline_draw_object_id)
            {
                continue;
            }

            // If the instance is ready we can consider adding it to the draw list
            if (InstanceState const* state = m_frame_instance_states[idx])
            {
                Model const* model = frame.instances.models[idx]->get();
                for (Mesh const& mesh : model->get_meshes())
                {
                    DrawCall dc{};
                    dc.transform = frame.instances.transforms[idx];
                    dc.index_buffer = model->get_index_buffer();
                    dc.vertex_buffer = model->get_vertex_buffer();
                    dc.input_layout_flags = model->get_element_usages(mesh.material_index);
                    dc.input_layout = model->get_vertex_layout(mesh.material_index);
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
    }

    JONO_EVENT("Submit");

    ctx.set_primitive_topology(PrimitiveTopology::TriangleList);

    // #TODO: Remove debug handling into a debug lighting system
    if (params.debug_mode != 0)
    {
        GraphicsResourceHandle buffers[2] = {
            m_cb_global->get_buffer(),
            m_cb_debug->get_buffer()
        };
        ctx.set_constant_buffers(ShaderStage::Vertex | ShaderStage::Pixel, 0, buffers);
    }
    else
    {
        GraphicsResourceHandle buffers[1] = {
            m_cb_global->get_buffer(),
        };
        ShaderStage s = ShaderStage::Vertex | ShaderStage::Pixel;
        ctx.set_constant_buffers(s, 0, buffers);
    }

    GraphicsResourceHandle prev_index = GraphicsResourceHandle::invalid();
    GraphicsResourceHandle prev_vertex = GraphicsResourceHandle::invalid();

    for (DrawCall const& dc : m_draw_calls)
    {
        ConstantBufferRef const& model_cb = m_cb_model;
        ModelCB* data = static_cast<ModelCB*>(model_cb->map(ctx));
        data->world = dc.transform;
        data->wv = hlslpp::mul(data->world, params.view);
        data->wvp = hlslpp::mul(data->world, vp);
        data->object_id = dc.object_id;
        model_cb->unmap(ctx);

        if (prev_index != dc.index_buffer)
        {
            ctx.set_index_buffer(dc.index_buffer, DXGI_FORMAT_R32_UINT, 0);
            prev_index = dc.index_buffer;
        }

        if (prev_vertex != dc.vertex_buffer)
        {
            ctx.set_vertex_buffers(0, { dc.vertex_buffer }, { sizeof(Model::VertexType) }, { 0 });
            prev_vertex = dc.vertex_buffer;
        }

        ctx.set_constant_buffers(ShaderStage::Vertex | ShaderStage::Pixel, 2, { model_cb->get_buffer() });

        // Setup the material render state
        {
            setup_renderstate(ctx, dc.input_layout, dc.input_layout_flags, dc.material, params);

            // The material only binds a pixel shader for the opaque pass; swap in the id shader here.
            if (params.pass == RenderPass::ObjectId)
            {
                ctx.set_pixel_shader(m_object_id_ps->as<ID3D11PixelShader>().Get());
            }
            else if (is_outline_pass(params.pass))
            {
                ctx.set_pixel_shader(m_outline_mask_ps->as<ID3D11PixelShader>().Get());
            }

            // Material apply binds its own cull state, which carries no depth bias. Shadow casters re-bind the biased
            // variant per draw (see update_shadow_rasterizer_state), keeping double-sided materials unculled.
            if (is_shadow_pass(params.pass))
            {
                GraphicsResourceHandle shadow_rs = dc.material->is_double_sided() ? m_shadow_rs_double_sided : m_shadow_rs;
                if (shadow_rs.is_valid())
                {
                    ctx.set_rasterizer_state(shadow_rs);
                }
            }

            ++m_frame_stats.n_draws;
            m_frame_stats.n_primitives += static_cast<u32>(dc.index_count / 3);
            ctx.draw_indexed(static_cast<u32>(dc.index_count), static_cast<u32>(dc.first_index), static_cast<u32>(dc.first_vertex));
        }
    }
}

void Renderer::prepare_shadow_pass()
{
    if (!m_shadow_map)
    {
        u32 num_cascades = MAX_CASCADES;
        auto res_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R32_TYPELESS, c_shadow_map_size, c_shadow_map_size, num_cascades);
        res_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        res_desc.MipLevels = 1;
        m_shadow_map = get_ri()->create_texture(res_desc, nullptr, "ShadowMap");
        if (!m_shadow_map)
        {
            ASSERTMSG(false, "Failed to create the shadowmap texture");
        }

        for (u32 i = 0; i < num_cascades; ++i)
        {
            auto view_desc = CD3D11_DEPTH_STENCIL_VIEW_DESC(get_ri()->get_raw_texture_2d(m_shadow_map), D3D11_DSV_DIMENSION_TEXTURE2DARRAY, DXGI_FORMAT_D32_FLOAT, 0, i);
            m_shadow_map_dsv[i] = get_ri()->create_depth_stencil_view(m_shadow_map, view_desc);
            if (!m_shadow_map_dsv[i])
            {
                ASSERTMSG(false, "Failed to create the shadowmap DSV");
            }

            auto srv_desc = CD3D11_SHADER_RESOURCE_VIEW_DESC(get_ri()->get_raw_texture_2d(m_shadow_map), D3D11_SRV_DIMENSION_TEXTURE2DARRAY, DXGI_FORMAT_R32_FLOAT, 0, UINT(-1), i, 1);
            m_debug_shadow_map_srv[i] = get_ri()->create_shader_resource_view(m_shadow_map, srv_desc);
            if (!m_debug_shadow_map_srv[i])
            {
                ASSERTMSG(false, "Failed to create the shadowmap SRV");
            }
        }

        auto srv_desc = CD3D11_SHADER_RESOURCE_VIEW_DESC(get_ri()->get_raw_texture_2d(m_shadow_map), D3D11_SRV_DIMENSION_TEXTURE2DARRAY, DXGI_FORMAT_R32_FLOAT);
        m_shadow_map_srv = get_ri()->create_shader_resource_view(m_shadow_map, srv_desc, "ShadowMap SRV");
        if (!m_shadow_map_srv)
        {
            ASSERTMSG(false, "Failed to create the shadowmap SRV");
        }
    }
}

void Renderer::begin_frame(RenderContext& ctx, RenderFrame const& frame)
{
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

    Viewport vp = Viewport{ 0.0f, 0.0f, static_cast<f32>(m_viewport_width), static_cast<f32>(m_viewport_height) };

    ctx.begin_frame();
    ctx.set_viewport(vp);
    ctx.clear_targets(m_output_texture.get_rtv(), m_output_dsv, float4(0.05f, 0.05f, 0.05f, 1.0f), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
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
    f32 n = camera.get_near();
    f32 f = camera.get_far();

    f32 z0 = n * pow(f / n, static_cast<f32>(cascade) / static_cast<f32>(num_cascades));
    f32 z1 = n * pow(f / n, static_cast<f32>(cascade + 1) / static_cast<f32>(num_cascades));

    Math::Frustum frustum = Math::Frustum::from_fov(z0, z1, camera.get_horizontal_fov(), camera.get_vertical_fov());

    float4x4 view = camera.get_view();
    frustum.transform(hlslpp::inverse(view));
    return frustum;
}

void Renderer::setup_renderstate(RenderContext& ctx, GraphicsResourceHandle vertex_layout, VertexLayoutFlags flags, MaterialInstance const* mat_instance, ViewParams const& params)
{
    // Bind anything coming from the material
    mat_instance->apply(ctx, vertex_layout, flags, params);

    // Bind the global textures coming from rendering systems
    if (params.pass == RenderPass::Opaque)
    {
        GraphicsResourceHandle views[] = {
            m_shadows_enabled ? m_shadow_map_srv : GraphicsResourceHandle::invalid(),
            m_output_depth_srv_copy,
            m_cubemap_srv,
            m_light_buffer->get_srv(),
            m_tile_light_index_buffer->get_srv(),
            m_per_tile_info_buffer->get_srv()
        };
        ctx.set_shader_resources(ShaderStage::Pixel, Texture_CSM, views);
    }
}

void Renderer::render_post_predebug(RenderContext& ctx)
{
    GPU_SCOPED_EVENT(&ctx, "Post:PreDebug");

    ShaderCreateParams params = ShaderCreateParams::pixel_shader("Source/Engine/shaders/DefaultPost.px.hlsl");
    ShaderRef post_shader = ShaderCache::instance()->find_or_create(params);

    params = ShaderCreateParams::vertex_shader("Source/Engine/shaders/DefaultPost.vx.hlsl");
    ShaderRef post_vs_shader = ShaderCache::instance()->find_or_create(params);

    ctx.set_index_buffer(GraphicsResourceHandle::invalid(), DXGI_FORMAT_UNKNOWN, 0);
    ctx.set_input_layout(post_vs_shader->get_input_layout());
    ctx.set_primitive_topology(PrimitiveTopology::TriangleList);

    ctx.set_vertex_shader(post_vs_shader->as<ID3D11VertexShader>().Get());
    ctx.set_pixel_shader(post_shader->as<ID3D11PixelShader>().Get());

    ctx.set_shader_resources(ShaderStage::Pixel, 0, { m_non_msaa_output_srv_copy });

    GraphicsResourceHandle buffer[] = { m_cb_post->get_buffer() };
    ctx.set_constant_buffers(ShaderStage::Pixel, 0, buffer);

    GraphicsResourceHandle sampler_states[] = {
        Graphics::get_sampler_state(SamplerState::MinMagMipLinear),
        Graphics::get_sampler_state(SamplerState::MinMagMipPoint)
    };
    ctx.set_samplers(ShaderStage::Pixel, 0, sampler_states);
    ctx.draw(3, 0);
}

void Renderer::render_post_postdebug(RenderContext& ctx)
{
    GPU_SCOPED_EVENT(&ctx, "Post:PostDebug");
}

void Renderer::update_shadow_rasterizer_state()
{
    if (m_shadow_rs.is_valid() && m_shadow_rs_settings == m_shadow_bias)
    {
        return;
    }

    // Hardware depth bias, applied to the caster depth written into the shadow map:
    //   bias = DepthBias * r + SlopeScaledDepthBias * max(|dz/dx|, |dz/dy|)   (clamped to DepthBiasClamp)
    // dz/dx is the caster's depth change per shadow texel, so the slope term is "N texels worth of depth along this
    // surface": exactly the error that causes acne, so it fixes steep surfaces without biasing flat ones.
    // r is the smallest depth step: for D32_FLOAT that is 2^(exponent(max z of the triangle) - 23).
    CD3D11_RASTERIZER_DESC desc{ CD3D11_DEFAULT() };
    switch (m_shadow_bias.cull_mode)
    {
        case ShadowBiasSettings::CullMode::Front:
            desc.CullMode = D3D11_CULL_FRONT;
            break;
        case ShadowBiasSettings::CullMode::None:
            desc.CullMode = D3D11_CULL_NONE;
            break;
        case ShadowBiasSettings::CullMode::Back:
        default:
            desc.CullMode = D3D11_CULL_BACK;
            break;
    }
    desc.DepthBias = m_shadow_bias.depth_bias;
    desc.SlopeScaledDepthBias = m_shadow_bias.slope_scaled_depth_bias;
    desc.DepthBiasClamp = m_shadow_bias.depth_bias_clamp;

    // Safe to release while the old state is still bound: the D3D11 context holds its own reference to it
    get_ri()->release_resource(m_shadow_rs);
    m_shadow_rs = get_ri()->create_rasterizer_state(desc, "ShadowCaster");

    // Double-sided materials render both faces in the shadow pass too, with the same bias
    desc.CullMode = D3D11_CULL_NONE;
    get_ri()->release_resource(m_shadow_rs_double_sided);
    m_shadow_rs_double_sided = get_ri()->create_rasterizer_state(desc, "ShadowCasterDoubleSided");

    m_shadow_rs_settings = m_shadow_bias;
}

void Renderer::draw_shadow_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "Shadows");

    prepare_shadow_pass();
    update_shadow_rasterizer_state();

    RenderWorldLight const* light = nullptr;

    // Retrieve the first directional light in the render world
    auto it = std::find_if(frame.lights.begin(), frame.lights.end(), [](RenderWorldLight const& l)
        { return l.is_directional() && l.get_casts_shadow(); });
    if (it != frame.lights.end())
    {
        light = &*it;
    }

    // Cascades are fitted to camera 0 in pre_render, which skips them without cameras
    if (!light || frame.cameras.empty())
    {
        return;
    }

    if (light->get_casts_shadow())
    {
        float3 direction = light->get_view_direction().xyz;
        float3 position = light->get_position().xyz;

        // Render out the cascades shadow map for the directional light
        std::array<bool, MAX_CASCADES> const& render_cascade = m_cascades_enabled;
        for (u32 i = 0; i < MAX_CASCADES; ++i)
        {
            GPU_SCOPED_EVENT(&ctx, fmt::format("Cascade {}", i).c_str());
            CascadeInfo const& info = light->get_cascade(i);

            ctx.set_target(GraphicsResourceHandle::invalid(), m_shadow_map_dsv[i]);
            ctx.clear_depth_stencil(m_shadow_map_dsv[i], D3D11_CLEAR_DEPTH, 1.0f, 0);

            if (!render_cascade[i])
            {
                continue;
            }

            ViewParams params{};
            params.view = info.view;
            params.proj = info.proj;
            params.view_position = position;
            params.view_direction = direction;
            params.pass = static_cast<RenderPass>(static_cast<u32>(RenderPass::ShadowCSM0) + i);
            params.viewport = Viewport(0.0f, 0.0f, static_cast<f32>(c_shadow_map_size), static_cast<f32>(c_shadow_map_size));
            params.debug_mode = m_debug_mode;
            draw_world(ctx, frame, params);
        }
    }
}

void Renderer::draw_z_pre_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "zprepass");

    ctx.set_target(GraphicsResourceHandle::invalid(), m_output_dsv);

    draw_view(ctx, frame, RenderPass::ZPrePass);
}

void Renderer::draw_opaque_pass(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "opaque");

    // Do a copy to our dsv tex for sampling during the opaque pass
    copy_depth(ctx);

    ctx.set_target(m_output_texture.get_rtv(), m_output_dsv);
    draw_view(ctx, frame, RenderPass::Opaque);
}

void Renderer::draw_post(RenderContext& ctx, RenderFrame const& frame)
{
    GPU_SCOPED_EVENT(&ctx, "Post");

    PostCB* data = static_cast<PostCB*>(m_cb_post->map(ctx));
    data->viewport_width = static_cast<f32>(m_drawable_area_width);
    data->viewport_height = static_cast<f32>(m_drawable_area_height);
    m_cb_post->unmap(ctx);

    if (!m_states)
    {
        m_states = std::make_unique<DirectX::CommonStates>(m_device);
        m_common_effect = std::make_unique<DirectX::BasicEffect>(m_device);
        m_common_effect->SetVertexColorEnabled(true);

        void const* shader_byte_code = nullptr;
        size_t byte_code_length = 0;
        m_common_effect->GetVertexShaderBytecode(&shader_byte_code, &byte_code_length);
        ENSURE_HR(m_device->CreateInputLayout(DirectX::DX11::VertexPositionColor::InputElements, DirectX::DX11::VertexPositionColor::InputElementCount, shader_byte_code, byte_code_length, m_layout.ReleaseAndGetAddressOf()));
    }

    // #TODO: Remove DirectXTK common states
    auto device_ctx = get_ri()->get_dx11_device_context();
    device_ctx->OMSetBlendState(m_states->Opaque(), nullptr, 0xFFFFFFFF);
    device_ctx->OMSetDepthStencilState(m_states->DepthRead(), 0);
    device_ctx->RSSetState(m_states->CullNone());

    device_ctx->IASetInputLayout(m_layout.Get());

    float4x4 view = float4x4::identity();
    float4x4 proj = float4x4::identity();
    if (RenderWorldCamera const* camera = frame.get_view_camera())
    {
        view = camera->get_view();
        proj = camera->get_proj();
    }

    using namespace DirectX;
    Shaders::float4x4 view4x4 = Shaders::float4x4(view);
    Shaders::float4x4 proj4x4 = Shaders::float4x4(proj);
    XMMATRIX xm_view = view4x4;
    XMMATRIX xm_proj = proj4x4;
    m_common_effect->SetView(xm_view);
    m_common_effect->SetProjection(xm_proj);
    m_common_effect->Apply(device_ctx);

    if (!frame.overlays.empty())
    {
        GPU_SCOPED_EVENT(&ctx, "Post:RenderOverlays");
        for (IOverlay* overlay : frame.overlays)
        {
            overlay->render_3d(ctx);
        }
    }

    // The DirectXTK effect above bound its shaders, input layout and rasterizer state directly on the
    // device context, so the RenderContext cache no longer matches the device.
    ctx.invalidate_state_cache();

    Viewport vp{};
    vp.width = static_cast<f32>(m_viewport_width);
    vp.height = static_cast<f32>(m_viewport_height);
    vp.x = 0.0f;
    vp.y = 0.0f;
    vp.min_z = 0.0f;
    vp.max_z = 1.0f;
    ctx.set_viewport(vp);

    // Resolve MSAA HDR scene target to non-MSAA HDR copy for post-processing
    if (m_msaa != MSAAMode::Off)
    {
        device_ctx->ResolveSubresource(get_ri()->get_raw_resource(m_non_msaa_output_tex_copy), 0, get_ri()->get_raw_resource(m_output_texture.get_resource()), 0, DXGI_FORMAT_R16G16B16A16_FLOAT);
    }
    else
    {
        device_ctx->CopyResource(get_ri()->get_raw_resource(m_non_msaa_output_tex_copy), get_ri()->get_raw_resource(m_output_texture.get_resource()));
    }

    ctx.set_target(m_non_msaa_output_rtv, GraphicsResourceHandle::invalid());
    render_post_predebug(ctx);

    // Selection outline on top of the tone-mapped image, so its colour is not affected by tone mapping
    draw_outline_composite(ctx);

    render_post_postdebug(ctx);

    vp.width = static_cast<f32>(m_drawable_area_width);
    vp.height = static_cast<f32>(m_drawable_area_height);
    vp.x = 0.0f;
    vp.y = 0.0f;
    vp.min_z = 0.0f;
    vp.max_z = 1.0f;
    ctx.set_viewport(vp);

    // Render main viewport ImGui
    if (frame.imgui_draw_data)
    {
        GPU_SCOPED_EVENT(&ctx, "ImGui");

        ctx.set_target(m_swapchain_rtv, GraphicsResourceHandle::invalid());
        ImGui_ImplDX11_RenderDrawData(frame.imgui_draw_data);
    }
}

void Renderer::create_object_id_targets(u32 w, u32 h)
{
    // Always non-MSAA: integer targets cannot be resolved, and we only ever read single texels.
    auto id_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R32_UINT, w, h, 1, 1, D3D11_BIND_RENDER_TARGET, D3D11_USAGE_DEFAULT, 0, 1, 0);
    m_object_id_tex = m_ri->create_texture(id_desc, nullptr, "ObjectId");
    m_object_id_rtv = m_ri->create_render_target_view(m_object_id_tex, "ObjectId RTV");

    // Separate depth buffer: the main depth buffer may be MSAA, which cannot be bound together with a non-MSAA target.
    auto depth_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_D32_FLOAT, w, h, 1, 1, D3D11_BIND_DEPTH_STENCIL, D3D11_USAGE_DEFAULT, 0, 1, 0);
    m_object_id_depth = m_ri->create_texture(depth_desc, nullptr, "ObjectId Depth");
    auto dsv_desc = CD3D11_DEPTH_STENCIL_VIEW_DESC(D3D11_DSV_DIMENSION_TEXTURE2D, DXGI_FORMAT_D32_FLOAT);
    m_object_id_dsv = m_ri->create_depth_stencil_view(m_object_id_depth, dsv_desc, "ObjectId DSV");
}

void Renderer::release_object_id_targets()
{
    m_ri->release_resource(m_object_id_rtv);
    m_ri->release_resource(m_object_id_tex);
    m_ri->release_resource(m_object_id_dsv);
    m_ri->release_resource(m_object_id_depth);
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
    // Walk the ring oldest first (the write slot is the oldest once the ring has wrapped).
    for (u32 i = 0; i < c_pick_readback_count; ++i)
    {
        PickReadback& readback = m_pick_readbacks[(m_pick_write_slot + i) % c_pick_readback_count];
        if (!readback.in_flight)
        {
            continue;
        }

        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT hr = ctx.m_context->Map(m_ri->get_raw_resource(readback.staging), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING)
        {
            // Copies complete in order, so anything newer is not ready either.
            break;
        }

        readback.in_flight = false;
        if (FAILED(hr))
        {
            LOG_WARNING(Graphics, "Failed to map object id readback (hr = {:#x})", static_cast<u32>(hr));
            continue;
        }

        u32 const object_id = *static_cast<u32 const*>(mapped.pData);
        ctx.m_context->Unmap(m_ri->get_raw_resource(readback.staging), 0);

        std::lock_guard lock{ m_pick_cs };
        m_pick_result = PickResult{ readback.request_id, object_id };
    }
}

void Renderer::draw_object_id_pass(RenderContext& ctx, RenderFrame const& frame)
{
    JONO_EVENT();

    // Collect results from earlier frames first, even if nothing new was requested.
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

    // Outside the rendered area or nothing to render with: answer "nothing" so the editor is not left waiting.
    if (!frame.get_view_camera() || request->x >= m_viewport_width || request->y >= m_viewport_height || request->x >= m_drawable_area_width || request->y >= m_drawable_area_height)
    {
        std::lock_guard lock{ m_pick_cs };
        m_pick_result = PickResult{ request->request_id, RenderWorldInstance::c_invalid_object_id };
        return;
    }

    PickReadback& readback = m_pick_readbacks[m_pick_write_slot];
    if (readback.in_flight)
    {
        // The GPU is more than c_pick_readback_count frames behind. Retry next frame unless a newer request arrived.
        std::lock_guard lock{ m_pick_cs };
        if (!m_pending_pick)
        {
            m_pending_pick = request;
        }
        return;
    }

    if (!m_object_id_ps)
    {
        ShaderCreateParams ps_params = ShaderCreateParams::pixel_shader("Source/Engine/shaders/ObjectId.px.hlsl");
        m_object_id_ps = ShaderCache::instance()->find_or_create(ps_params);
    }

    GPU_SCOPED_EVENT(&ctx, "ObjectId");

    // v2 of the design: only render when a pick is pending. The whole target is still rendered;
    // a scissor rect around the cursor would be a cheap follow-up.
    ctx.set_target(m_object_id_rtv, m_object_id_dsv);
    ctx.clear_targets(m_object_id_rtv, m_object_id_dsv, float4(0.0f, 0.0f, 0.0f, 0.0f), D3D11_CLEAR_DEPTH, 1.0f, 0);
    draw_view(ctx, frame, RenderPass::ObjectId);
    ctx.set_target(GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid());

    // Copy only the texel under the cursor; 4 bytes cross to the CPU.
    D3D11_BOX box{};
    box.left = request->x;
    box.top = request->y;
    box.front = 0;
    box.right = request->x + 1;
    box.bottom = request->y + 1;
    box.back = 1;
    ctx.m_context->CopySubresourceRegion(m_ri->get_raw_resource(readback.staging), 0, 0, 0, 0, m_ri->get_raw_resource(m_object_id_tex), 0, &box);

    readback.request_id = request->request_id;
    readback.in_flight = true;
    m_pick_write_slot = (m_pick_write_slot + 1) % c_pick_readback_count;
}

void Renderer::create_outline_targets(u32 w, u32 h)
{
    // The mask shares m_output_dsv, so it needs the same sample count and quality as the main target.
    UINT quality_levels = 0;
    m_device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8_UNORM, m_aa_desc.Count, &quality_levels);
    if (m_aa_desc.Quality >= quality_levels)
    {
        LOG_WARNING(Graphics, "R8G8_UNORM does not support MSAA {}x quality {}; selection outline disabled", m_aa_desc.Count, m_aa_desc.Quality);
        return;
    }

    auto mask_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R8G8_UNORM, w, h, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, m_aa_desc.Count, m_aa_desc.Quality);
    m_outline_mask = m_ri->create_texture(mask_desc, nullptr, "Outline Mask");
    m_outline_mask_rtv = m_ri->create_render_target_view(m_outline_mask, "Outline Mask RTV");

    if (m_msaa != MSAAMode::Off)
    {
        // The full-screen passes read single texels, so resolve the MSAA mask into a plain texture first
        mask_desc.SampleDesc.Count = 1;
        mask_desc.SampleDesc.Quality = 0;
        mask_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        m_outline_mask_resolved = m_ri->create_texture(mask_desc, nullptr, "Outline Mask (Resolved)");
        m_outline_mask_srv = m_ri->create_shader_resource_view(m_outline_mask_resolved, "Outline Mask (Resolved) SRV");
    }
    else
    {
        m_outline_mask_srv = m_ri->create_shader_resource_view(m_outline_mask, "Outline Mask SRV");
    }

    auto jfa_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R16G16_UINT, w, h, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, 1, 0);
    for (u32 i = 0; i < m_outline_jfa_tex.size(); ++i)
    {
        std::string const name = fmt::format("Outline JFA {}", i);
        m_outline_jfa_tex[i] = m_ri->create_texture(jfa_desc, nullptr, name);
        m_outline_jfa_rtv[i] = m_ri->create_render_target_view(m_outline_jfa_tex[i], name);
        m_outline_jfa_srv[i] = m_ri->create_shader_resource_view(m_outline_jfa_tex[i], name);
    }
}

void Renderer::release_outline_targets()
{
    m_outline_ready = false;

    m_ri->release_resource(m_outline_mask_srv);
    m_ri->release_resource(m_outline_mask_rtv);
    m_ri->release_resource(m_outline_mask_resolved);
    m_ri->release_resource(m_outline_mask);

    for (u32 i = 0; i < m_outline_jfa_tex.size(); ++i)
    {
        m_ri->release_resource(m_outline_jfa_srv[i]);
        m_ri->release_resource(m_outline_jfa_rtv[i]);
        m_ri->release_resource(m_outline_jfa_tex[i]);
    }
}

void Renderer::update_outline_cb(RenderContext& ctx, u32 jump_step)
{
    OutlineCB* cb = static_cast<OutlineCB*>(m_cb_outline->map(ctx));
    // The targets are drawable-sized; only the viewport part of them is rendered
    cb->viewport_width = std::min(m_viewport_width, get_drawable_width());
    cb->viewport_height = std::min(m_viewport_height, get_drawable_height());
    cb->jump_step = jump_step;
    cb->width = m_outline_draw_width;
    cb->visible_colour = m_outline_visible_colour;
    cb->occluded_colour = m_outline_occluded_colour;
    m_cb_outline->unmap(ctx);

    ctx.set_constant_buffers(ShaderStage::Pixel, 0, { m_cb_outline->get_buffer() });
}

void Renderer::draw_fullscreen_pass(RenderContext& ctx, std::shared_ptr<Shader> const& ps, GraphicsResourceHandle rtv, Span<GraphicsResourceHandle> srvs)
{
    // Unbind the inputs first: with ping-pong targets the previous pass's input is this pass's output
    ctx.set_shader_resources(ShaderStage::Pixel, 0, { GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid() });
    ctx.set_target(rtv, GraphicsResourceHandle::invalid());
    ctx.set_shader_resources(ShaderStage::Pixel, 0, srvs);

    ctx.set_index_buffer(GraphicsResourceHandle::invalid(), DXGI_FORMAT_UNKNOWN, 0);
    ctx.set_input_layout(m_fullscreen_vs->get_input_layout());
    ctx.set_primitive_topology(PrimitiveTopology::TriangleList);
    ctx.set_vertex_shader(m_fullscreen_vs->as<ID3D11VertexShader>().Get());
    ctx.set_pixel_shader(ps->as<ID3D11PixelShader>().Get());
    ctx.draw(3, 0);
}

void Renderer::draw_outline_mask_pass(RenderContext& ctx, RenderFrame const& frame)
{
    JONO_EVENT();

    m_outline_ready = false;
    m_outline_draw_object_id = frame.selected_object_id;
    if (m_outline_draw_object_id == RenderWorldInstance::c_invalid_object_id || !m_outline_mask_rtv || !frame.get_view_camera())
    {
        return;
    }

    if (!m_outline_mask_ps)
    {
        m_outline_mask_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineMask.px.hlsl"));
        m_outline_jfa_init_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineJfaInit.px.hlsl"));
        m_outline_jfa_step_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineJfaStep.px.hlsl"));
        m_outline_composite_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/OutlineComposite.px.hlsl"));
        m_fullscreen_vs = ShaderCache::instance()->find_or_create(ShaderCreateParams::vertex_shader("Source/Engine/shaders/DefaultPost.vx.hlsl"));
    }

    GPU_SCOPED_EVENT(&ctx, "SelectionOutline");

    // 1. Mask: r = coverage (no depth test), g = visible (depth tested against the scene, read-only)
    {
        GPU_SCOPED_EVENT(&ctx, "Mask");
        ctx.set_target(m_outline_mask_rtv, m_output_dsv);
        ctx.clear_render_target(m_outline_mask_rtv, float4(0.0f, 0.0f, 0.0f, 0.0f));
        draw_view(ctx, frame, RenderPass::OutlineCoverage);
        draw_view(ctx, frame, RenderPass::OutlineVisible);
        ctx.set_target(GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid());

        if (m_msaa != MSAAMode::Off)
        {
            ctx.m_context->ResolveSubresource(m_ri->get_raw_resource(m_outline_mask_resolved), 0, m_ri->get_raw_resource(m_outline_mask), 0, DXGI_FORMAT_R8G8_UNORM);
        }
    }

    // 2. Jump flood: every texel ends up holding the nearest coverage pixel ("seed").
    {
        GPU_SCOPED_EVENT(&ctx, "JumpFlood");

        ctx.set_depth_stencil_state(Graphics::get_depth_stencil_state(DepthStencilState::NoDepth), 0);
        ctx.set_blend_state(Graphics::get_blend_state(BlendState::Default), {}, 0xffffffff);
        ctx.set_rasterizer_state(Graphics::get_rasterizer_state(RasterizerState::CullNone));

        update_outline_cb(ctx, 0);
        draw_fullscreen_pass(ctx, m_outline_jfa_init_ps, m_outline_jfa_rtv[0], { m_outline_mask_srv });

        // Steps first, first/2, ..., 1 reach up to 2 * first - 1 pixels. The composite needs width + 1
        // (1 pixel soft edge), so first = bit_ceil(width + 2) / 2.
        u32 const width_px = static_cast<u32>(std::ceil(std::max(m_outline_draw_width, 0.0f)));
        u32 src = 0;
        for (u32 step = std::bit_ceil(width_px + 2) / 2; step > 0; step /= 2)
        {
            update_outline_cb(ctx, step);
            draw_fullscreen_pass(ctx, m_outline_jfa_step_ps, m_outline_jfa_rtv[1 - src], { m_outline_jfa_srv[src] });
            src = 1 - src;
        }
        m_outline_jfa_result = src;

        ctx.set_shader_resources(ShaderStage::Pixel, 0, { GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid() });
    }

    m_outline_ready = true;

    // draw_post's 3D overlays draw into whatever is bound, which used to be the opaque pass's target
    ctx.set_target(m_output_texture.get_rtv(), m_output_dsv);
}

void Renderer::draw_outline_composite(RenderContext& ctx)
{
    if (!m_outline_ready)
    {
        return;
    }

    GPU_SCOPED_EVENT(&ctx, "SelectionOutline:Composite");

    ctx.set_depth_stencil_state(Graphics::get_depth_stencil_state(DepthStencilState::NoDepth), 0);
    ctx.set_blend_state(Graphics::get_blend_state(BlendState::AlphaBlendColourOnly), {}, 0xffffffff);
    ctx.set_rasterizer_state(Graphics::get_rasterizer_state(RasterizerState::CullNone));

    update_outline_cb(ctx, 0);
    draw_fullscreen_pass(ctx, m_outline_composite_ps, m_non_msaa_output_rtv, { m_outline_jfa_srv[m_outline_jfa_result], m_outline_mask_srv });

    // Next frame renders into these, so don't leave them bound as inputs
    ctx.set_shader_resources(ShaderStage::Pixel, 0, { GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid() });
    ctx.set_blend_state(Graphics::get_blend_state(BlendState::Default), {}, 0xffffffff);
}

void Renderer::copy_depth(RenderContext& ctx)
{
    // #TODO: Implement copy_depth function
    ctx.m_context->CopyResource(m_ri->get_raw_texture_2d(m_output_depth_copy), m_ri->get_raw_texture_2d(m_output_depth));
}

} // namespace Graphics
