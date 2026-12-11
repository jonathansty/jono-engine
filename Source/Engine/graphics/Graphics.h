#pragma once

#include "Graphics/GpuDevice.h"
#include "PrecisionTimer.h"
#include "ShaderCompiler.h"
#include "core/singleton.h"

enum class DepthStencilState : u32
{
    Default,
    GreaterEqual = Default,
    Equal,
    LessEqual,
    NoDepth,
    LessEqualReadOnly, // LessEqual test without depth writes
    Num
};
ENUM_UNDERLYING_TYPE(DepthStencilState);
char const* depth_stencil_state_to_string(DepthStencilState state);

enum class BlendState : u32
{
    Default,
    AlphaBlend,
    WriteRed,   // No blending, only writes the red channel
    WriteGreen, // No blending, only writes the green channel
    AlphaBlendColourOnly, // AlphaBlend that leaves the destination alpha untouched
    Num
};
ENUM_UNDERLYING_TYPE(BlendState);
char const* blend_state_to_string(BlendState state);

enum class RasterizerState : u32
{
    Default,
    CullNone = Default,
    CullFront,
    CullBack,
    Num
};
ENUM_UNDERLYING_TYPE(RasterizerState);
char const* rasterizer_state_to_string(RasterizerState state);

enum class SamplerState : u32
{
    MinMagMipLinear,
    MinMagMipPoint,
    MinMagMipLinearClamp,
    MinMagMipPointClamp,
    Num
};
ENUM_UNDERLYING_TYPE(SamplerState);
char const* sampler_state_to_string(SamplerState state);

namespace Graphics
{
struct ShaderCreateParams;

extern bool g_enable_shadow_rendering;
extern bool g_enable_csm0;
extern bool g_enable_csm1;
extern bool g_enable_csm2;
extern bool g_enable_csm3;

struct DeviceContext;

// Entry point for the graphics. Initializes default D3D11 objects for usage later
void init();

// On shutdown the application should call this to release all handles to the device, context and the common states.
void deinit();

ENGINE_API std::shared_ptr<class Shader> get_error_shader_px();
ENGINE_API std::shared_ptr<class Shader> get_error_shader_vx();

// Creates the GpuDevice's shared samplers (indexed by GpuDevice::Sampler). Mirrors the old D3D11 sampler states,
// including the white border on the Clamp variants. Called from GpuDevice::init.
ENGINE_API GpuDevice::SamplerSet create_shared_samplers(gfx::RHI& rhi);

} // namespace Graphics
