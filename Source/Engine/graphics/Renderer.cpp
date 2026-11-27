#include "engine.pch.h"
#include "Renderer.h"

#include "CommandLine.h"
#include "core/Material.h"
#include "core/MaterialResource.h"
#include "Graphics/ShaderCache.h"
#include "Logging.h"
#include "RenderWorld.h"

#include "GameEngine.h"

#include "Debug.h"
#include "RendererDebug.h"

#include "ShaderCache.h"
#include "Graphics/ShaderStage.h"

#include "Memory.h"

#include "Engine/Shaders/CommonShared.h"
#include "Graphics/StructuredBuffer.h"

namespace Graphics
{
using Helpers::safe_release;

static f32 s_box_size = 15.0f;

void Renderer::Init(RenderInterface* renderInterface, EngineCfg const& settings, GameCfg const& game_settings, Cli::CommandLine const& cmdline)
{
    MEMORY_TAG(MemoryCategory::Graphics);

    m_Visibility = std::make_unique<class VisibilityManager>();

    m_FrameStats = {};

    _msaa = settings.msaa;
    _engine_settings = settings;
    _game_settings = game_settings;

    m_RI = renderInterface;
    ASSERT(m_RI);
    _device = m_RI->get_dx11_device();

    _debug_tool = std::make_unique<RendererDebugTool>(this);
    GameEngine::instance()->get_overlay_manager()->register_overlay(_debug_tool.get());

    m_CBGlobal = ConstantBuffer::create(m_RI, sizeof(GlobalCB), true, BufferUsage::Dynamic, nullptr);
    m_CBModel = ConstantBuffer::create(m_RI, sizeof(ModelCB), true, BufferUsage::Dynamic, nullptr);
    m_CBDebug = ConstantBuffer::create(m_RI, sizeof(DebugCB), true, BufferUsage::Dynamic, nullptr);
    m_CBPost = ConstantBuffer::create(m_RI, sizeof(PostCB), true, BufferUsage::Dynamic, nullptr);

    // Setup Light buffer
    {
        _light_buffer = GPUStructuredBuffer::create(m_RI, sizeof(ProcessedLight), c_MaxLights, true, BufferUsage::Dynamic);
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
		int nrChannels;
		stbi_uc* data = stbi_load(faces[i].data(), &width, &height, &nrChannels, 4);

		CD3D11_TEXTURE2D_DESC desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 1,0);
		desc.ArraySize = 1;
		desc.MipLevels = 1;
		D3D11_SUBRESOURCE_DATA subresource{};
		subresource.pSysMem = data; 
		subresource.SysMemPitch = width * sizeof(stbi_uc) * 4;
		ComPtr<ID3D11Texture2D> tex{};
		ENSURE_HR(_device->CreateTexture2D(&desc, &subresource, tex.GetAddressOf()));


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
	ENSURE_HR(_device->CreateTexture2D(&cubemap_desc, nullptr, &cubemap));

	for (size_t i = 0; i < faces.size(); ++i)
	{
		_device_ctx->CopySubresourceRegion(cubemap.Get(), D3D11CalcSubresource(0, (UINT)i, mip_levels), 0, 0, 0, intermediate[i].Get(), D3D11CalcSubresource(0, 0, mip_levels), nullptr);
	}
	_cubemap = cubemap;
	D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
	srv_desc.TextureCube.MipLevels = mip_levels;
	srv_desc.TextureCube.MostDetailedMip = 0;
	srv_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
	ENSURE_HR(_device->CreateShaderResourceView(_cubemap.Get(), &srv_desc, _cubemap_srv.GetAddressOf()));
	_device_ctx->GenerateMips(_cubemap_srv.Get());
#endif
}

void Renderer::InitForWindow(SDL_Window* window)
{
    MEMORY_TAG(MemoryCategory::Graphics);

    assert(!m_Window);
    m_Window = window;
    SDL_GetWindowSize(window, (int*)&m_DrawableAreaWidth, (int*)&m_DrawableAreaHeight);

    {
        // Initially start out with the window as our viewport. This will most likely get
        // resized when ImGui creates our viewport control
        m_ViewportPos = { 0, 0 };
        m_ViewportWidth = m_DrawableAreaWidth;
        m_ViewportHeight = m_DrawableAreaHeight;

        ResizeSwapchain(m_ViewportWidth, m_ViewportHeight);
    }

    if (_d2d_rt)
    {
        // set alias mode
        _d2d_rt->SetAntialiasMode(_d2d_aa_mode);

        // Create a brush.
        _d2d_rt->CreateSolidColorBrush((D2D1::ColorF)D2D1::ColorF::Black, &_color_brush);
    }
}

void Renderer::DeInit()
{
    MEMORY_TAG(MemoryCategory::Graphics);

    GameEngine::instance()->get_overlay_manager()->unregister_overlay(_debug_tool.get());

    get_ri()->flush();

    release_frame_resources();
    release_device_resources();
}

void Renderer::release_device_resources()
{
    safe_release(_color_brush);
    safe_release(_dwrite_factory);
    safe_release(_d2d_factory);
}

void Renderer::release_frame_resources()
{
    // Release all the MSAA copies
    // #TODO: Release all resources created in renderer using RI
    m_RI->release_resource(_non_msaa_output_tex);
    m_RI->release_resource(_non_msaa_output_tex_copy);
    m_RI->release_resource(_non_msaa_output_srv);
    m_RI->release_resource(_non_msaa_output_srv_copy);
    m_RI->release_resource(_non_msaa_output_rtv);

    safe_release(_d2d_rt);

    m_RI->release_resource(_swapchain);
    m_RI->release_resource(_swapchain_rtv);
    m_RI->release_resource(_swapchain_srv);

    m_OutputTexture = {};

    m_RI->release_resource(_output_depth);
    m_RI->release_resource(_output_depth_copy);
    m_RI->release_resource(_output_depth_srv);
    m_RI->release_resource(_output_depth_srv_copy);

    m_RI->release_resource(_output_dsv);
}

void Renderer::ResizeSwapchain(u32 w, u32 h)
{
    assert(m_Window);

    m_DrawableAreaWidth = w;
    m_DrawableAreaHeight = h;

    LOG_VERBOSE(Graphics, "Resizing swapchain to {}x{}", w, h);
    DXGI_FORMAT swapchain_format = DXGI_FORMAT_R8G8B8A8_UNORM;
    _swapchain_format = swapchain_format;

    // Create MSAA render target that resolves to non-msaa swapchain
    DXGI_SAMPLE_DESC aa_desc{};
    switch (_msaa)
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

    UINT qualityLevels;
    _device->CheckMultisampleQualityLevels(swapchain_format, _aa_desc.Count, &qualityLevels);
    aa_desc.Quality = (_msaa != MSAAMode::Off) ? qualityLevels - 1 : 0;

    // Release the textures before re-creating the swapchain
    if (_swapchain)
    {
        release_frame_resources();
    }

    // Create the 3D output target
    {
        auto output_desc = CD3D11_TEXTURE2D_DESC(
            DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
            w,
            h,
            1,
            1,
            D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
            D3D11_USAGE_DEFAULT, 0, aa_desc.Count, aa_desc.Quality);

        m_OutputTexture.create(output_desc, true, true, false);

        // This texture is used to output to a image in imgui
        output_desc.SampleDesc.Count = 1;
        output_desc.SampleDesc.Quality = 0;

        std::string debugName = "non msaa output";
        _non_msaa_output_tex = m_RI->create_texture(output_desc, nullptr, debugName);
        _non_msaa_output_srv = m_RI->create_shader_resource_view(_non_msaa_output_tex, debugName);
        _non_msaa_output_rtv = m_RI->create_render_target_view(_non_msaa_output_tex, debugName);

        debugName = "non msaa output copy";
        _non_msaa_output_tex_copy = m_RI->create_texture(output_desc, nullptr, debugName);
        _non_msaa_output_srv_copy = m_RI->create_shader_resource_view(_non_msaa_output_tex_copy, debugName);
    }

    // Create the 3D depth target
    auto depth_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R16_TYPELESS, w, h, 1, 1, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, aa_desc.Count, aa_desc.Quality);
    _output_depth = m_RI->create_texture(depth_desc, nullptr, "Main Depth");
    _output_depth_copy = m_RI->create_texture(depth_desc, nullptr, "Main Depth (COPY)");

    auto view_dim = D3D11_DSV_DIMENSION_TEXTURE2D;
    auto srv_view_dim = D3D11_SRV_DIMENSION_TEXTURE2D;
    if (_msaa != MSAAMode::Off)
    {
        view_dim = D3D11_DSV_DIMENSION_TEXTURE2DMS;
        srv_view_dim = D3D11_SRV_DIMENSION_TEXTURE2DMS;
    }

    ID3D11Texture2D* depth = m_RI->get_raw_texture_2d(_output_depth);
    auto dsv_desc = CD3D11_DEPTH_STENCIL_VIEW_DESC(depth, view_dim, DXGI_FORMAT_D16_UNORM);
    _output_dsv = m_RI->create_depth_stencil_view(_output_depth, dsv_desc, "Renderer::Output Depth");

    auto srv_desc = CD3D11_SHADER_RESOURCE_VIEW_DESC(depth, srv_view_dim, DXGI_FORMAT_R16_UNORM);
    _output_depth_srv = m_RI->create_shader_resource_view(_output_depth, srv_desc, "Renderer::Output Depth");
    _output_depth_srv_copy = m_RI->create_shader_resource_view(_output_depth_copy, srv_desc, "Renderer::Output Depth(COPY)");

    // Either create the swapchain or retrieve the existing description
    DXGI_SWAP_CHAIN_DESC desc{};
    if (_swapchain)
    {
        // Release swapchain resources before trying to resize
        get_ri()->release_resource(_swapchain_rtv);
        get_ri()->release_resource(_swapchain_srv);

        get_ri()->resize_swapchain(_swapchain, w, h);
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
        if (SDL_GetWindowWMInfo(m_Window, &info))
        {
            desc.OutputWindow = info.info.win.window;
        }

        SDL_PixelFormatEnum pixelFormat = (SDL_PixelFormatEnum)SDL_GetWindowPixelFormat(m_Window);

        if (_game_settings.fullscreen_mode == GameCfg::FullScreenMode::Windowed || _game_settings.fullscreen_mode == GameCfg::FullScreenMode::BorderlessWindowed)
        {
            desc.Windowed = TRUE;
        }
        else
        {
            desc.Windowed = false;
        }
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
        _swapchain = get_ri()->create_swapchain(desc, "Swapchain");
    }

    // Recreate the views
    GraphicsResourceHandle backBuffer = get_ri()->get_swapchain_buffer(_swapchain, 0);
    assert(backBuffer);
    _swapchain_rtv = get_ri()->create_render_target_view(backBuffer, "Swapchain RTV");
    _swapchain_srv = get_ri()->create_shader_resource_view(backBuffer, "Swapchain SRV");
    get_ri()->release_resource(backBuffer);

    ////ComPtr<ID3D11Texture2D> backBuffer;
    ////_swapchain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    // SUCCEEDED(_device->CreateRenderTargetView(backBuffer.Get(), NULL, &_swapchain_rtv));
    // SUCCEEDED(_device->CreateShaderResourceView(backBuffer.Get(), NULL, &_swapchain_srv));
    // set_debug_name(backBuffer.Get(), "Swapchain::Output");

    // Create the D2D target for 2D rendering
    int display = SDL_GetWindowDisplayIndex(m_Window);

    float dpi, hdpi, vdpi;
    SDL_GetDisplayDPI(display, &dpi, &hdpi, &vdpi);

    D2D1_RENDER_TARGET_PROPERTIES rtp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, D2D1_ALPHA_MODE_PREMULTIPLIED), (FLOAT)hdpi, (FLOAT)vdpi);

    ComPtr<IDXGISurface> surface;
    m_RI->get_raw_resource(m_OutputTexture.get_resource())->QueryInterface(surface.GetAddressOf());

    if (_d2d_factory)
    {
        SUCCEEDED(_d2d_factory->CreateDxgiSurfaceRenderTarget(surface.Get(), rtp, &_d2d_rt));
        set_debug_name(surface.Get(), "[D2D] Output");

        _d2d_rt->SetAntialiasMode(_d2d_aa_mode);
    }
}

void Renderer::PreRender(RenderContext& ctx, RenderWorld const& world)
{
    JONO_EVENT();
    GPU_SCOPED_EVENT(&ctx, "PreRender");

    // Update the debug buffers
    {
        extern int g_DebugMode;
        DebugCB* debug_data = (DebugCB*)m_CBDebug->map(ctx);
        debug_data->m_VisualizeMode = g_DebugMode;
        m_CBDebug->unmap(ctx);
    }

    // Update the cameras
    for (auto& cam : world.get_cameras())
    {
        // Update our view camera to properly match the viewport aspect
        cam->set_aspect((f32)m_ViewportWidth / (f32)m_ViewportHeight);
        cam->update();
    }

    // Update all the render world instances
    for (std::shared_ptr<RenderWorldInstance> const& inst : world.get_instances())
    {
        // Finalise a render instance after it's done loading
        if (inst->_model && inst->_model->is_loaded() && !inst->is_finalised())
        {
            inst->finalise();
        }

        // Update all material instances and other dynamic data
        inst->update();
    }

    // Update directional light frustums, NEEDS to happen before visibility
    shared_ptr<RenderWorldLight> directional_light = nullptr;
    {
        // Retrieve the first directional light in the render world
        auto it = std::find_if(world.get_lights().begin(), world.get_lights().end(), [](auto const& light)
            { return light->is_directional() && light->get_casts_shadow(); });
        if (it != world.get_lights().end())
        {
            directional_light = *it;
        }

        if (!directional_light)
        {
            return;
        }

        float4x4 light_space = directional_light->get_view();
        if (directional_light->get_casts_shadow())
        {
            float4x4 view = world.get_light(0)->get_view();
            float3 direction = world.get_light(0)->get_view_direction().xyz;
            float3 position = world.get_light(0)->get_position().xyz;

            std::vector<CascadeInfo> matrices;
            for (u32 i = 0; i < MAX_CASCADES; ++i)
            {
                Math::Frustum box_light = get_cascade_frustum(world.get_camera(0), i, MAX_CASCADES);

                // Transform to light view space
                box_light.transform(light_space);

                // Calculate the extents(in light  space)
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
                hlslpp::store(center, (float*)&xm_center);
                hlslpp::store(extents, (float*)&xm_extents);
                auto box = DirectX::BoundingBox(xm_center, xm_extents);

                f32 z_range = max_extents.z - min_extents.z;

                center = hlslpp::mul(float4(center, 1.0), hlslpp::inverse(light_space)).xyz;
                float3 new_center = center - direction * z_range;
                float4x4 new_projection = float4x4::orthographic(hlslpp::projection(hlslpp::frustum(-box.Extents.x, box.Extents.x, -box.Extents.y, box.Extents.y, 0.0f, z_range * 1.5f), hlslpp::zclip::zero));
                float4x4 new_view = float4x4::look_at(new_center, center, float3{ 0.0f, 1.0f, 0.0f });

                matrices.push_back({ center, new_view, new_projection, hlslpp::mul(new_view, new_projection) });
            }

            directional_light->update_cascades(matrices);
        }
    }

    // Register our visible instances and calculate visibilities for main view?
    {
        JONO_EVENT("Visibility");
        m_Visibility->reset();

        for (std::shared_ptr<RenderWorldInstance> const& inst : world.get_instances())
        {
            if (inst->is_ready())
            {
                m_Visibility->add_instance(inst.get());
            }
        }

        VisibilityParams params{};
        params.frustum[VisiblityFrustum_Main] = get_frustum_world(world, 0);

        for (int i = 0; i < MAX_CASCADES; ++i)
        {
            params.frustum[VisiblityFrustum_CSM0 + i] = Math::Frustum::from_vp(directional_light->get_cascade(i).vp);
        }
        m_Visibility->run(params);
    }

    // Light culling step is scheduled here.
    // 1. CPU frustum culling
    // 2. F+ tiled culling

    // 1. CPU Frustum culling
    {
        // Collect all local lights and update our light buffer
        ScopedBufferAccess access{ ctx, _light_buffer.get() };
        ProcessedLight* light_data = static_cast<ProcessedLight*>(access.get_ptr());
        u32 n_lights = 0;
        u32 n_directional_lights = 0;
        for (std::shared_ptr<RenderWorldLight> const& light : world.get_lights())
        {
            if (!light->is_directional())
            {
                ProcessedLight& data = *light_data;
                data.position = light->get_position();
                data.direction = Shaders::float3(hlslpp::normalize(light->get_view_direction().xyz));
                data.range = light->get_range();
                data.color = light->get_colour();
                data.cone = hlslpp::cos(float1(light->get_cone_angle()));
                data.outer_cone = hlslpp::cos(float1(light->get_outer_cone_angle()));

                using LightType = RenderWorldLight::LightType;
                switch (light->get_type())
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
        _num_lights = n_lights;
        _num_directional_lights = n_directional_lights;
    }

    // 2. F+ GPU Tiled culling
    {
        constexpr u32 tile_res = FPLUS_TILE_RES;
        float width = GameEngine::instance()->GetWindowSize().x;
        float height = GameEngine::instance()->GetWindowSize().y;

        u32 tiles_x = (u32)ceilf(width / tile_res);
        u32 tiles_y = (u32)ceilf(height / tile_res);

        _num_tiles_x = tiles_x;

        struct FPlusCB
        {
            Shaders::float4x4 proj_inv;
            Shaders::float4x4 view;

            int num_tiles_x;
            int num_tiles_y;
            int number_of_lights;
        };

        // #TODO: Resize buffers to match screen size
        if (!_per_tile_info_buffer)
        {
            _per_tile_info_buffer = GPUByteBuffer::create(m_RI, tiles_x * tiles_y * sizeof(u32), false, BufferUsage::Default);
            _tile_light_index_buffer = GPUByteBuffer::create(m_RI, tiles_x * tiles_y * FPLUS_MAX_NUM_LIGHTS_PER_TILE * sizeof(u32), false, BufferUsage::Default);

            ShaderCreateParams cs_params = ShaderCreateParams::compute_shader("Source/Engine/shaders/ForwardPlus_Cull.hlsl");
            cs_params.params.flags = ShaderCompiler::CompilerFlags::CompileDebug;
            _fplus_cull_shader = ShaderCache::instance()->find_or_create(cs_params);

            _fplus_cb = ConstantBuffer::create(get_ri(), sizeof(FPlusCB), true, BufferUsage::Dynamic);
        }

        shared_ptr<RenderWorldCamera> camera = world.get_camera(0);

        // Update CB
        {
            ScopedBufferAccess fplus_cb_lock = ScopedBufferAccess(ctx, _fplus_cb.get());
            FPlusCB& cb = *(FPlusCB*)fplus_cb_lock.get_ptr();
            cb.num_tiles_x = tiles_x;
            cb.num_tiles_y = tiles_y;
            cb.number_of_lights = _num_lights;

            cb.view = camera->get_view();
            cb.proj_inv = hlslpp::inverse(camera->get_proj());
        }

        ctx.set_target(GraphicsResourceHandle::invalid(), GraphicsResourceHandle::invalid());

        ComputeItem item{};
        item.srvs = {
            _light_buffer->get_srv(),
            _output_depth_srv
        };
        item.uavs = {
            _tile_light_index_buffer->get_uav(),
            _per_tile_info_buffer->get_uav()
        };
        item.cbs = {
            _fplus_cb->get_buffer()
        };
        item.shader = _fplus_cull_shader->as<ID3D11ComputeShader>().Get();
        item.dispatch_x = tiles_x;
        item.dispatch_y = tiles_y;
        ctx.execute_compute_item(item);
    }
}

void Renderer::DrawView(RenderContext& ctx, RenderWorld const& world, RenderPass::Value pass)
{
    GPU_SCOPED_EVENT(&ctx, "Renderer::render_view");

    // Setup global constant buffer
    std::shared_ptr<RenderWorldCamera> camera = world.get_view_camera();

    ViewParams params{};
    params.proj = camera->get_proj();
    params.view = camera->get_view();
    params.view_position = camera->get_position();

    params.view_direction = camera->get_view_direction().xyz;
    params.pass = pass;

    // Viewport depends on the actual imgui window

    // CD3D11_VIEWPORT viewport = CD3D11_VIEWPORT(_output_tex, _output_rtv);
    //   params.viewport.x = viewport.TopLeftX;
    //   params.viewport.y = viewport.TopLeftY;
    //   params.viewport.width = viewport.Width;
    //   params.viewport.height = viewport.Height;
    //   params.viewport.minZ = viewport.MinDepth;
    //   params.viewport.maxZ = viewport.MaxDepth;

    // For the world we always render from the top left corner
    params.viewport.x = 0.0;
    params.viewport.y = 0.0;
    params.viewport.width = (f32)m_ViewportWidth;
    params.viewport.height = (f32)m_ViewportHeight;
    params.viewport.min_z = 0.0f;
    params.viewport.max_z = 1.0f;

    DrawWorld(ctx, world, params);
}

void Renderer::DrawWorld(RenderContext& ctx, RenderWorld const& world, ViewParams const& params)
{
    std::string passName = RenderPass::ToString(params.pass);
    GPU_SCOPED_EVENT(&ctx, passName.c_str());

    // Setup some defaults. At the moment these are applied for each pass. However
    // ideally we would be able to have more detailed logic here to decided based on pass and mesh/material
    {
        DepthStencilState depth_stencil_state = DepthStencilState::Equal;
        if (params.pass == RenderPass::ZPrePass || RenderPass::IsShadowPass(params.pass))
        {
            depth_stencil_state = DepthStencilState::LessEqual;
        }

        std::array<GraphicsResourceHandle, 4> samplers = {
            Graphics::GetSamplerState(SamplerState::MinMagMip_Linear),
            Graphics::GetSamplerState(SamplerState::MinMagMip_Point),
            Graphics::GetSamplerState(SamplerState::MinMagMip_LinearClamp),
            Graphics::GetSamplerState(SamplerState::MinMagMip_PointClamp)
        };
        ctx.set_samplers(ShaderStage::Pixel, 0, samplers);

        ctx.set_depth_stencil_state(Graphics::GetDepthStencilState(depth_stencil_state), 0);
        ctx.set_rasterizer_state(Graphics::GetRasterizerState(RasterizerState::CullBack));
        ctx.set_blend_state(Graphics::GetBlendState(BlendState::Default), {}, 0xffffffff);
        ctx.set_viewports({ params.viewport });
    }

    GlobalCB* global = (GlobalCB*)m_CBGlobal->map(ctx);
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

    global->num_directional_lights = std::min<u32>(u32(_num_directional_lights), MAX_DIRECTIONAL_LIGHTS);
    global->num_lights = _num_lights;
    global->num_tiles_x = _num_tiles_x;

    // Process all the lights
    RenderWorld::LightCollection const& lights = world.get_lights();
    for (u32 i = 0; i < lights.size(); ++i)
    {
        DirectionalLightInfo* info = global->lights + i;
        shared_ptr<RenderWorldLight> l = lights[i];
        if (l->is_directional())
        {
            info->direction = float4(l->get_view_direction().xyz, 0.0f);
            info->colour = float4(l->get_colour(), 1.0f);

            // Each directional light could have N cascades so we need to store orthographic projects for each light
            // CascadeInfo const& cascade_info = l->get_cascade(0);
            info->light_space = float4x4::identity();

            if (s_EnableShadowRendering)
            {
                info->num_cascades = MAX_CASCADES;
                for (int j = 0; j < MAX_CASCADES; ++j)
                {
                    f32 n = world.get_camera(0)->get_near();
                    f32 f = world.get_camera(0)->get_far();

                    f32 z0 = n * pow(f / n, f32(j) / f32(MAX_CASCADES));
                    f32 z1 = n * pow(f / n, f32(j + 1) / f32(MAX_CASCADES));
                    info->cascade_distance[j] = float4(z1);
                    info->cascade[j] = l->get_cascade(j).vp;
                }
            }
            else
            {
                info->num_cascades = 0;
                for (int j = 0; j < MAX_CASCADES; ++j)
                {
                    info->cascade_distance[j] = {};
                    info->cascade[j] = {};
                }
            }
        }
    }
    m_CBGlobal->unmap(ctx);

    float4x4 vp = hlslpp::mul(params.view, params.proj);

    {
        JONO_EVENT("GenerateDrawCalls");

        VisibilityFrustum frustum = VisiblityFrustum_Main;
        if (RenderPass::IsShadowPass(params.pass))
        {
            frustum = (VisibilityFrustum)(VisiblityFrustum_CSM0 + (params.pass - RenderPass::Shadow_CSM0));
        }

        std::vector<RenderWorldInstance*> const& instances = m_Visibility->get_visible_instances(frustum);
        m_DrawCalls.reserve(instances.size());
        m_DrawCalls.clear();

        // #TODO: Pull this information from visibile lists
        for (RenderWorldInstance const* inst : instances)
        {
            // If the instance is ready we can consider adding it to the draw list
            if (inst->is_ready())
            {
                Model const* model = inst->_model->get();
                for (Mesh const& mesh : model->get_meshes())
                {
                    DrawCall dc{};
                    dc._transform = inst->_transform;
                    dc._index_buffer = model->get_index_buffer();
                    dc._vertex_buffer = model->get_vertex_buffer();
                    dc._input_layout_flags = model->get_element_usages(mesh.material_index);
                    dc._input_layout = model->get_vertex_layout(mesh.material_index);
                    dc._material = inst->GetMaterialInstance(mesh.material_index);
                    dc._first_index = mesh.first_index;
                    dc._first_vertex = mesh.first_vertex;
                    dc._index_count = mesh.index_count;
#ifdef _DEBUG
                    dc._model = model;
#endif
                    m_DrawCalls.push_back(dc);
                }
            }
        }
    }

    JONO_EVENT("Submit");

    ctx.set_primitive_topology(PrimitiveTopology::TriangleList);

    // #TODO: Remove debug handling into a debug lighting system
    extern int g_DebugMode;
    if (g_DebugMode != 0)
    {
        GraphicsResourceHandle buffers[3] = {
            m_CBGlobal->get_buffer(),
            m_CBDebug->get_buffer()
        };
        ctx.set_constant_buffers(ShaderStage::Vertex | ShaderStage::Pixel, 0, buffers);
    }
    else
    {
        GraphicsResourceHandle buffers[1] = {
            m_CBGlobal->get_buffer(),
        };
        ShaderStage s = ShaderStage::Vertex | ShaderStage::Pixel;
        ctx.set_constant_buffers(s, 0, buffers);
    }

    GraphicsResourceHandle prev_index = GraphicsResourceHandle::invalid();
    GraphicsResourceHandle prev_vertex = GraphicsResourceHandle::invalid();

    for (DrawCall const& dc : m_DrawCalls)
    {
        ConstantBufferRef const& model_cb = m_CBModel;
        ModelCB* data = (ModelCB*)model_cb->map(ctx);
        data->world = dc._transform;
        data->wv = hlslpp::mul(data->world, params.view);
        data->wvp = hlslpp::mul(data->world, vp);
        model_cb->unmap(ctx);

        if (prev_index != dc._index_buffer)
        {
            ctx.set_index_buffer(dc._index_buffer, DXGI_FORMAT_R32_UINT, 0);
            prev_index = dc._index_buffer;
        }

        if (prev_vertex != dc._vertex_buffer)
        {
            ctx.set_vertex_buffers(0, { dc._vertex_buffer }, { sizeof(Model::VertexType) }, { 0 });

            prev_vertex = dc._vertex_buffer;
        }

        GraphicsResourceHandle buffers[1] = {
            model_cb->get_buffer()
        };
        ctx.set_constant_buffers(ShaderStage::Vertex | ShaderStage::Pixel, 2, { model_cb->get_buffer() });

        // Setup the material render state
        {
            setup_renderstate(ctx, dc._input_layout, dc._input_layout_flags, dc._material, params);

            ++m_FrameStats.n_draws;
            m_FrameStats.n_primitives += u32(dc._index_count / 3);
            ctx.draw_indexed((u32)dc._index_count, (u32)dc._first_index, (u32)dc._first_vertex);
        }
    }
}

void Renderer::PrepareShadowPass()
{
    if (!_shadow_map)
    {
        u32 num_cascades = MAX_CASCADES;
        auto res_desc = CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_R32_TYPELESS, 2048, 2048, num_cascades);
        res_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        res_desc.MipLevels = 1;
        _shadow_map = get_ri()->create_texture(res_desc, nullptr, "ShadowMap");
        if (!_shadow_map)
        {
            ASSERTMSG(false, "Failed to create the shadowmap texture");
        }

        for (u32 i = 0; i < num_cascades; ++i)
        {
            auto view_desc = CD3D11_DEPTH_STENCIL_VIEW_DESC(get_ri()->get_raw_texture_2d(_shadow_map), D3D11_DSV_DIMENSION_TEXTURE2DARRAY, DXGI_FORMAT_D32_FLOAT, 0, i);
            _shadow_map_dsv[i] = get_ri()->create_depth_stencil_view(_shadow_map, view_desc);
            if (!_shadow_map_dsv)
            {
                ASSERTMSG(false, "Failed to create the shadowmap DSV");
            }

            auto srv_desc = CD3D11_SHADER_RESOURCE_VIEW_DESC(get_ri()->get_raw_texture_2d(_shadow_map), D3D11_SRV_DIMENSION_TEXTURE2DARRAY, DXGI_FORMAT_R32_FLOAT, 0, UINT(-1), i, 1);
            _debug_shadow_map_srv[i] = get_ri()->create_shader_resource_view(_shadow_map, srv_desc);
            if (!_debug_shadow_map_srv[i])
            {
                ASSERTMSG(false, "Failed to create the shadowmap SRV");
            }
        }

        auto srv_desc = CD3D11_SHADER_RESOURCE_VIEW_DESC(get_ri()->get_raw_texture_2d(_shadow_map), D3D11_SRV_DIMENSION_TEXTURE2DARRAY, DXGI_FORMAT_R32_FLOAT);
        _shadow_map_srv = get_ri()->create_shader_resource_view(_shadow_map, srv_desc, "ShadowMap SRV");
        if (!_shadow_map_srv)
        {
            ASSERTMSG(false, "Failed to create the shadowmap SRV");
        }
    }
}

void Renderer::BeginFrame(RenderContext& ctx)
{
    JONO_EVENT();

    m_FrameStats = {};

    GameEngine* engine = GameEngine::instance();
    Viewport vp = Viewport{ 0.0f, 0.0f, engine->GetViewportSize().x, engine->GetViewportSize().y };

    ctx.begin_frame();
    ctx.set_viewport(vp);
    ctx.clear_targets(m_OutputTexture.get_rtv(), _output_dsv, float4(0.05f, 0.05f, 0.05f, 1.0f), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
}

void Renderer::EndFrame(RenderContext& ctx)
{
}

Math::Frustum Renderer::get_frustum_world(RenderWorld const& world, u32 cam) const
{
    shared_ptr<RenderWorldCamera> camera = world.get_camera(cam);
    return Math::Frustum::from_vp(camera->get_vp());
}

Math::Frustum Renderer::get_cascade_frustum(shared_ptr<RenderWorldCamera> const& camera, u32 cascade, u32 num_cascades) const
{
    f32 n = camera->get_near();
    f32 f = camera->get_far();

    f32 z0 = n * pow(f / n, f32(cascade) / f32(num_cascades));
    f32 z1 = n * pow(f / n, f32(cascade + 1) / f32(num_cascades));

    Math::Frustum frustum = Math::Frustum::from_fov(z0, z1, camera->get_horizontal_fov(), camera->get_vertical_fov());

    float4x4 view = camera->get_view();
    frustum.transform(hlslpp::inverse(view));
    return frustum;
}

void Renderer::setup_renderstate(RenderContext& ctx, GraphicsResourceHandle vertexLayout, VertexLayoutFlags flags, MaterialInstance const* mat_instance, ViewParams const& params)
{
    // Bind anything coming from the material
    mat_instance->apply(ctx, vertexLayout, flags, params);

    // Bind the global textures coming from rendering systems
    if (params.pass == RenderPass::Opaque)
    {
        GraphicsResourceHandle views[] = {
            s_EnableShadowRendering ? _shadow_map_srv : GraphicsResourceHandle::invalid(),
            _output_depth_srv_copy,
            _cubemap_srv,
            _light_buffer->get_srv(),
            _tile_light_index_buffer->get_srv(),
            _per_tile_info_buffer->get_srv()
        };
        ctx.set_shader_resources(ShaderStage::Pixel, Texture_CSM, views);
    }
}

void Renderer::render_post_predebug(RenderContext& ctx)
{
    GPU_SCOPED_EVENT(&ctx, "Post:PreDebug");

    ShaderCreateParams params = ShaderCreateParams::pixel_shader("Source/Engine/Shaders/default_post_px.hlsl");
    ShaderRef post_shader = ShaderCache::instance()->find_or_create(params);

    params = ShaderCreateParams::vertex_shader("Source/Engine/Shaders/default_post_vx.hlsl");
    ShaderRef post_vs_shader = ShaderCache::instance()->find_or_create(params);

    ctx.set_index_buffer(GraphicsResourceHandle::invalid(), DXGI_FORMAT_UNKNOWN, 0);
    ctx.set_input_layout(post_vs_shader->GetInputLayout());
    ctx.set_primitive_topology(PrimitiveTopology::TriangleList);

    ctx.set_vertex_shader(post_vs_shader->as<ID3D11VertexShader>().Get());
    ctx.set_pixel_shader(post_shader->as<ID3D11PixelShader>().Get());

    ctx.set_shader_resources(ShaderStage::Pixel, 0, { _non_msaa_output_srv_copy });

    GraphicsResourceHandle buffer[] = { m_CBPost->get_buffer() };
    ctx.set_constant_buffers(ShaderStage::Pixel, 0, buffer);

    GraphicsResourceHandle sampler_states[] = {
        Graphics::GetSamplerState(SamplerState::MinMagMip_Linear),
        Graphics::GetSamplerState(SamplerState::MinMagMip_Point)
    };
    ctx.set_samplers(ShaderStage::Pixel, 0, sampler_states);
    ctx.draw(3, 0);
}

void Renderer::render_post_postdebug(RenderContext& ctx)
{
    GPU_SCOPED_EVENT(&ctx, "Post:PostDebug");
}

void Renderer::DrawShadowPass(RenderContext& ctx, RenderWorld const& world)
{
    GPU_SCOPED_EVENT(&ctx, "Shadows");

    PrepareShadowPass();

    shared_ptr<RenderWorldLight> light = nullptr;

    // Retrieve the first directional light in the render world
    auto it = std::find_if(world.get_lights().begin(), world.get_lights().end(), [](auto const& light)
        { return light->is_directional() && light->get_casts_shadow(); });
    if (it != world.get_lights().end())
    {
        light = *it;
    }

    if (!light)
    {
        return;
    }

    float4x4 light_space = light->get_view();
    if (light->get_casts_shadow())
    {
        float4x4 view = world.get_light(0)->get_view();
        float3 direction = world.get_light(0)->get_view_direction().xyz;
        float3 position = world.get_light(0)->get_position().xyz;

        // Render out the cascades shadow map for the directional light
        bool renderCascade[4] = { s_EnableCSM0, s_EnableCSM1, s_EnableCSM2, s_EnableCSM3 };
        for (u32 i = 0; i < MAX_CASCADES; ++i)
        {
            GPU_SCOPED_EVENT(&ctx, fmt::format("Cascade {}", i).c_str());
            CascadeInfo const& info = light->get_cascade(i);

            ctx.set_target(GraphicsResourceHandle::invalid(), _shadow_map_dsv[i]);
            ctx.clear_depth_stencil(_shadow_map_dsv[i], D3D11_CLEAR_DEPTH, 1.0f, 0);

            if (!renderCascade[i])
            {
                continue;
            }

            ViewParams params{};
#if 0 
			params.proj = proj;
			params.view = light_view;
#else
            params.view = info.view;
            params.proj = info.proj;
#endif
            params.view_position = position;
            params.view_direction = direction;
            params.pass = RenderPass::Value(RenderPass::Shadow_CSM0 + i);
            params.viewport = Viewport(0.0f, 0.0f, 2048.0f, 2048.0f);
            DrawWorld(ctx, world, params);
        }
    }
}

void Renderer::DrawZPrePass(RenderContext& ctx, RenderWorld const& world)
{
    GPU_SCOPED_EVENT(&ctx, "zprepass");

    ctx.set_target(GraphicsResourceHandle::invalid(), _output_dsv);

    DrawView(ctx, world, RenderPass::ZPrePass);
}

void Renderer::DrawOpaquePass(RenderContext& ctx, RenderWorld const& world)
{
    GPU_SCOPED_EVENT(&ctx, "opaque");

    // Do a copy to our dsv tex for sampling during the opaque pass
    CopyDepth(ctx);

    ctx.set_target(m_OutputTexture.get_rtv(), _output_dsv);
    DrawView(ctx, world, Graphics::RenderPass::Opaque);
}

void Renderer::DrawPost(RenderContext& ctx, RenderWorld const& world, shared_ptr<OverlayManager> const& overlays, bool doImgui)
{
    GPU_SCOPED_EVENT(&ctx, "Post");

    PostCB* data = (PostCB*)m_CBPost->map(ctx);
    data->m_ViewportWidth = (f32)(m_DrawableAreaWidth);
    data->m_ViewportHeight = (f32)(m_DrawableAreaHeight);
    m_CBPost->unmap(ctx);

    if (!_states)
    {
        _states = std::make_unique<DirectX::CommonStates>(_device);
        _common_effect = std::make_unique<DirectX::BasicEffect>(_device);
        _common_effect->SetVertexColorEnabled(true);

        void const* shader_byte_code;
        size_t byte_code_length;
        _common_effect->GetVertexShaderBytecode(&shader_byte_code, &byte_code_length);
        ENSURE_HR(_device->CreateInputLayout(DirectX::DX11::VertexPositionColor::InputElements, DirectX::DX11::VertexPositionColor::InputElementCount, shader_byte_code, byte_code_length, _layout.ReleaseAndGetAddressOf()));
    }

    // #TODO: Remove DirectXTK common states
    auto deviceCtx = get_ri()->get_dx11_device_context();
    deviceCtx->OMSetBlendState(_states->Opaque(), nullptr, 0xFFFFFFFF);
    deviceCtx->OMSetDepthStencilState(_states->DepthRead(), 0);
    deviceCtx->RSSetState(_states->CullNone());

    deviceCtx->IASetInputLayout(_layout.Get());

    float4x4 view = float4x4::identity();
    float4x4 proj = float4x4::identity();
    if (world.get_view_camera())
    {
        view = world.get_view_camera()->get_view();
        proj = world.get_view_camera()->get_proj();
    }

    using namespace DirectX;
    Shaders::float4x4 view4x4 = Shaders::float4x4(view);
    Shaders::float4x4 proj4x4 = Shaders::float4x4(proj);
    XMMATRIX xm_view = view4x4;
    XMMATRIX xm_proj = proj4x4;
    _common_effect->SetView(xm_view);
    _common_effect->SetProjection(xm_proj);
    _common_effect->Apply(deviceCtx);

    if (overlays)
    {
        GPU_SCOPED_EVENT(&ctx, "Post:RenderOverlays");
        overlays->Render3D(ctx);
    }

    Viewport vp{};
    vp.width = static_cast<float>(m_ViewportWidth);
    vp.height = static_cast<float>(m_ViewportHeight);
    vp.x = 0.0f;
    vp.y = 0.0f;
    vp.min_z = 0.0f;
    vp.max_z = 1.0f;
    ctx.set_viewport(vp);

    // Resolve msaa to non msaa for imgui render
    deviceCtx->ResolveSubresource(get_ri()->get_raw_resource(_non_msaa_output_tex), 0, get_ri()->get_raw_resource(m_OutputTexture.get_resource()), 0, _swapchain_format);

    // Copy the non-msaa world render so we can sample from it in the post pass
    deviceCtx->CopyResource(get_ri()->get_raw_resource(_non_msaa_output_tex_copy), get_ri()->get_raw_resource(_non_msaa_output_tex));
    ctx.set_target(_non_msaa_output_rtv, GraphicsResourceHandle::invalid());
    render_post_predebug(ctx);

    render_post_postdebug(ctx);

    vp.width = static_cast<float>(m_DrawableAreaWidth);
    vp.height = static_cast<float>(m_DrawableAreaHeight);
    vp.x = 0.0f;
    vp.y = 0.0f;
    vp.min_z = 0.0f;
    vp.max_z = 1.0f;
    ctx.set_viewport(vp);

    // Render main viewport ImGui
    if (doImgui)
    {
        GPU_SCOPED_EVENT(&ctx, "ImGui");

        ctx.set_target(_swapchain_rtv, GraphicsResourceHandle::invalid());
        ImDrawData* imguiData = &get_global_context()->m_graphics_thread->m_FrameData.m_DrawData;
        ImGui_ImplDX11_RenderDrawData(imguiData);
    }
}

void Renderer::CopyDepth(RenderContext& ctx)
{
    // #TODO: Implement CopyDepth function
    ctx.m_context->CopyResource(m_RI->get_raw_texture_2d(_output_depth_copy), m_RI->get_raw_texture_2d(_output_depth));
}

} // namespace Graphics
