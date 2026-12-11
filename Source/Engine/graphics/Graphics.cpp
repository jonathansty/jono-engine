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

static std::shared_ptr<Shader> s_error_ps = nullptr;
static std::shared_ptr<Shader> s_error_vs = nullptr;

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
        parameters.path = "Source/Engine/shaders/Error.px.slang";
        parameters.params.entry_point = "main";
        parameters.params.flags = ShaderCompiler::CompilerFlags::CompileDebug;
        parameters.params.stage = ShaderStage::Pixel;
        parameters.params.defines.push_back({ "LIGHTING_MODEL", "LIGHTING_MODEL_BLINN_PHONG" });

        s_error_ps = ShaderCache::instance()->find_or_create(parameters);
        ASSERTMSG(s_error_ps, "Failed to create error shader (\"{}\")", parameters.path.c_str());

        parameters.path = "Source/Engine/shaders/Error.vx.slang";
        parameters.params.stage = ShaderStage::Vertex;
        s_error_vs = ShaderCache::instance()->find_or_create(parameters);
        ASSERTMSG(s_error_vs, "Failed to create error shader (\"{}\")", parameters.path.c_str());
    }
}

void deinit()
{
    s_error_ps.reset();
    s_error_vs.reset();

    TextureHandle::deinit();
    ShaderCache::shutdown();
}

std::shared_ptr<Graphics::Shader> get_error_shader_px()
{
    return s_error_ps;
}

std::shared_ptr<Graphics::Shader> get_error_shader_vx()
{
    return s_error_vs;
}

// Mirrors the four D3D11 SamplerState objects this file used to create. Each entry starts from the D3D11 default
// (CD3D11_SAMPLER_DESC(CD3D11_DEFAULT): linear, AddressUVW CLAMP, MaxAnisotropy 1, MinLOD -FLT_MAX, MaxLOD FLT_MAX),
// then applies the same overrides as before:
//   MinMagMipLinear       linear,  U/V WRAP, W CLAMP (default)
//   MinMagMipPoint        point,   U/V WRAP, W CLAMP (default)
//   MinMagMipLinearClamp  linear,  UVW BORDER, border (1,1,1,1) = opaque white
//   MinMagMipPointClamp   point,   UVW BORDER, border (1,1,1,1) = opaque white
// Anisotropy is left off (D3D11 used the linear/point filters, which ignore MaxAnisotropy). MinLOD -FLT_MAX becomes
// min_lod 0: mip 0 is the first level, so the magnification result is the same. MaxLOD FLT_MAX is LodClampNone.
static gfx::SamplerHandle create_shared_sampler(gfx::RHI& rhi, SamplerState state, gfx::SamplerFilter filter,
                                                gfx::SamplerAddressMode address_uv, gfx::SamplerAddressMode address_w,
                                                gfx::SamplerBorderColor border_color)
{
    gfx::SamplerDesc desc{};
    desc.debug_name = sampler_state_to_string(state);
    desc.min_filter = filter;
    desc.mag_filter = filter;
    desc.mipmap_mode = filter == gfx::SamplerFilter::Linear ? gfx::SamplerMipmapMode::Linear : gfx::SamplerMipmapMode::Nearest;
    desc.address_u = address_uv;
    desc.address_v = address_uv;
    desc.address_w = address_w;
    desc.border_color = border_color;
    desc.max_anisotropy = 1.0f;
    return rhi.create_sampler(desc);
}

std::array<gfx::SamplerHandle, static_cast<u32>(GpuDevice::Sampler::Count)> create_shared_samplers(gfx::RHI& rhi)
{
    std::array<gfx::SamplerHandle, static_cast<u32>(GpuDevice::Sampler::Count)> samplers{};

    samplers[static_cast<u32>(GpuDevice::Sampler::MinMagMipLinear)] = create_shared_sampler(
        rhi, SamplerState::MinMagMipLinear, gfx::SamplerFilter::Linear, gfx::SamplerAddressMode::Repeat,
        gfx::SamplerAddressMode::ClampToEdge, gfx::SamplerBorderColor::OpaqueBlack);

    samplers[static_cast<u32>(GpuDevice::Sampler::MinMagMipPoint)] = create_shared_sampler(
        rhi, SamplerState::MinMagMipPoint, gfx::SamplerFilter::Nearest, gfx::SamplerAddressMode::Repeat,
        gfx::SamplerAddressMode::ClampToEdge, gfx::SamplerBorderColor::OpaqueBlack);

    samplers[static_cast<u32>(GpuDevice::Sampler::MinMagMipLinearClamp)] = create_shared_sampler(
        rhi, SamplerState::MinMagMipLinearClamp, gfx::SamplerFilter::Linear, gfx::SamplerAddressMode::ClampToBorder,
        gfx::SamplerAddressMode::ClampToBorder, gfx::SamplerBorderColor::OpaqueWhite);

    samplers[static_cast<u32>(GpuDevice::Sampler::MinMagMipPointClamp)] = create_shared_sampler(
        rhi, SamplerState::MinMagMipPointClamp, gfx::SamplerFilter::Nearest, gfx::SamplerAddressMode::ClampToBorder,
        gfx::SamplerAddressMode::ClampToBorder, gfx::SamplerBorderColor::OpaqueWhite);

    return samplers;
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
