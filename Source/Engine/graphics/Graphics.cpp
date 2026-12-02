#include "engine.pch.h"
#include "Graphics.h"

#include "core/ModelResource.h"
#include "core/TextureResource.h"
#include "Shader.h"
#include "ShaderCache.h"
#include "Renderer.h"
#include "RendererDebug.h"

namespace Graphics
{

static std::array<GraphicsResourceHandle, static_cast<u32>(DepthStencilState::Num)> s_depth_stencil_states;
static std::array<GraphicsResourceHandle, static_cast<u32>(BlendState::Num)> s_blend_states;
static std::array<GraphicsResourceHandle, static_cast<u32>(RasterizerState::Num)> s_raster_states;
static std::array<GraphicsResourceHandle, static_cast<u32>(SamplerState::Num)> s_sampler_states;

static std::shared_ptr<Shader> s_error_ps = nullptr;
static std::shared_ptr<Shader> s_error_vs = nullptr;

static void create_dss(CD3D11_DEPTH_STENCIL_DESC const& ds_desc, DepthStencilState state);
static void create_rss(CD3D11_RASTERIZER_DESC const& rs_desc, RasterizerState state);
static void create_ss(CD3D11_SAMPLER_DESC const& ss_desc, SamplerState state);
static void create_bs(CD3D11_BLEND_DESC const& bs_desc, BlendState state);

bool g_enable_shadow_rendering = true;
bool g_enable_csm0 = true;
bool g_enable_csm1 = true;
bool g_enable_csm2 = true;
bool g_enable_csm3 = true;

void init()
{
    ShaderCache::create();

    // Create error shaders
    {
        ShaderCreateParams parameters{};
        parameters.path = "Source/Engine/shaders/Error.hlsl";
        parameters.params.entry_point = "main";
        parameters.params.flags = ShaderCompiler::CompilerFlags::CompileDebug;
        parameters.params.stage = ShaderStage::Pixel;
        parameters.params.defines.push_back({ "LIGHTING_MODEL", "LIGHTING_MODEL_BLINN_PHONG" });

        s_error_ps = ShaderCache::instance()->find_or_create(parameters);
        ASSERTMSG(s_error_ps, "Failed to create error shader (\"{}\")", parameters.path.c_str());

        parameters.path = "Source/Engine/shaders/Error.hlsl";
        parameters.params.stage = ShaderStage::Vertex;
        s_error_vs = ShaderCache::instance()->find_or_create(parameters);
        ASSERTMSG(s_error_vs, "Failed to create error shader (\"{}\")", parameters.path.c_str());
    }

    // Depth Stencil
    {
        CD3D11_DEPTH_STENCIL_DESC ds_desc{ CD3D11_DEFAULT() };
        ds_desc.DepthFunc = D3D11_COMPARISON_GREATER_EQUAL;
        create_dss(ds_desc, DepthStencilState::GreaterEqual);

        ds_desc.DepthFunc = D3D11_COMPARISON_EQUAL;
        create_dss(ds_desc, DepthStencilState::Equal);

        ds_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        create_dss(ds_desc, DepthStencilState::LessEqual);

        ds_desc.DepthFunc = D3D11_COMPARISON_NEVER;
        ds_desc.DepthEnable = false;
        ds_desc.StencilEnable = false;
        create_dss(ds_desc, DepthStencilState::NoDepth);

        ds_desc = CD3D11_DEPTH_STENCIL_DESC{ CD3D11_DEFAULT() };
        ds_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        ds_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        create_dss(ds_desc, DepthStencilState::LessEqualReadOnly);
    }

    // Blend states
    {
        CD3D11_BLEND_DESC bs_desc{ CD3D11_DEFAULT() };
        create_bs(bs_desc, BlendState::Default);

        bs_desc.IndependentBlendEnable = FALSE;
        bs_desc.RenderTarget[0].BlendEnable = true;
        bs_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bs_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bs_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bs_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bs_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        bs_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        create_bs(bs_desc, BlendState::AlphaBlend);

        bs_desc = CD3D11_BLEND_DESC{ CD3D11_DEFAULT() };
        bs_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
        create_bs(bs_desc, BlendState::WriteRed);

        bs_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_GREEN;
        create_bs(bs_desc, BlendState::WriteGreen);

        bs_desc = CD3D11_BLEND_DESC{ CD3D11_DEFAULT() };
        bs_desc.RenderTarget[0].BlendEnable = true;
        bs_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bs_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bs_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bs_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
        create_bs(bs_desc, BlendState::AlphaBlendColourOnly);
    }

    // Rasterizer states
    {
        CD3D11_RASTERIZER_DESC rs_desc{ CD3D11_DEFAULT() };
        rs_desc.CullMode = D3D11_CULL_NONE;
        create_rss(rs_desc, RasterizerState::CullNone);

        rs_desc.CullMode = D3D11_CULL_FRONT;
        create_rss(rs_desc, RasterizerState::CullFront);

        rs_desc.CullMode = D3D11_CULL_BACK;
        create_rss(rs_desc, RasterizerState::CullBack);
    }

    // Samplers
    {
        CD3D11_SAMPLER_DESC sampler{ CD3D11_DEFAULT() };
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        sampler.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        create_ss(sampler, SamplerState::MinMagMipLinear);

        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        create_ss(sampler, SamplerState::MinMagMipPoint);

        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
        sampler.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
        sampler.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        sampler.BorderColor[0] = 1.0f;
        sampler.BorderColor[1] = 1.0f;
        sampler.BorderColor[2] = 1.0f;
        sampler.BorderColor[3] = 1.0f;
        create_ss(sampler, SamplerState::MinMagMipLinearClamp);

        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        create_ss(sampler, SamplerState::MinMagMipPointClamp);
    }
}

void deinit()
{
    s_error_ps.reset();
    s_error_vs.reset();

    TextureHandle::deinit();
    ShaderCache::shutdown();

    auto clear_fn = [](GraphicsResourceHandle& ptr)
    {
        ptr = GraphicsResourceHandle::invalid();
    };
    std::for_each(s_depth_stencil_states.begin(), s_depth_stencil_states.end(), clear_fn);
    std::for_each(s_blend_states.begin(), s_blend_states.end(), clear_fn);
    std::for_each(s_raster_states.begin(), s_raster_states.end(), clear_fn);
    std::for_each(s_sampler_states.begin(), s_sampler_states.end(), clear_fn);
}

GraphicsResourceHandle get_blend_state(BlendState blend_state)
{
    return s_blend_states[*blend_state];
}

GraphicsResourceHandle get_rasterizer_state(RasterizerState rasterizer_state)
{
    return s_raster_states[*rasterizer_state];
}

GraphicsResourceHandle get_depth_stencil_state(DepthStencilState depth_stencil_state)
{
    return s_depth_stencil_states[*depth_stencil_state];
}

GraphicsResourceHandle get_sampler_state(SamplerState sampler_state)
{
    return s_sampler_states[*sampler_state];
}

std::shared_ptr<Graphics::Shader> get_error_shader_px()
{
    return s_error_ps;
}

std::shared_ptr<Graphics::Shader> get_error_shader_vx()
{
    return s_error_vs;
}

static void create_dss(CD3D11_DEPTH_STENCIL_DESC const& ds_desc, DepthStencilState state)
{
    s_depth_stencil_states[*state] = get_ri()->create_depth_stencil_state(ds_desc, depth_stencil_state_to_string(state));
}

static void create_rss(CD3D11_RASTERIZER_DESC const& rs_desc, RasterizerState state)
{
    s_raster_states[*state] = get_ri()->create_rasterizer_state(rs_desc, rasterizer_state_to_string(state));
}

static void create_ss(CD3D11_SAMPLER_DESC const& ss_desc, SamplerState state)
{
    s_sampler_states[*state] = get_ri()->create_sampler_state(ss_desc, sampler_state_to_string(state));
}

static void create_bs(CD3D11_BLEND_DESC const& bs_desc, BlendState state)
{
    s_blend_states[*state] = get_ri()->create_blend_state(bs_desc, blend_state_to_string(state));
}

} // namespace Graphics

char const* depth_stencil_state_to_string(DepthStencilState state)
{
    static char const* const c_strings[*DepthStencilState::Num] = {
        "GreaterEqual",
        "Equal",
        "LessEqual",
        "NoDepth",
        "LessEqualReadOnly"
    };

    return c_strings[*state];
}

char const* blend_state_to_string(BlendState state)
{
    static char const* const c_strings[*BlendState::Num] = {
        "Default",
        "AlphaBlend",
        "WriteRed",
        "WriteGreen",
        "AlphaBlendColourOnly"
    };
    return c_strings[*state];
}

char const* rasterizer_state_to_string(RasterizerState state)
{
    static char const* const c_strings[*RasterizerState::Num] = {
        "CullNone",
        "CullFront",
        "CullBack"
    };
    return c_strings[*state];
}

char const* sampler_state_to_string(SamplerState state)
{
    static char const* const c_strings[*SamplerState::Num] = {
        "MinMagMipLinear",
        "MinMagMipPoint",
        "MinMagMipLinearClamp",
        "MinMagMipPointClamp"
    };
    return c_strings[*state];
}
