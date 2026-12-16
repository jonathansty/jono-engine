#pragma once

#include <d3d11.h>
#include <dxgi.h>

#include "Graphics/GraphicsResourceHandle.h"
#include "PrecisionTimer.h"
#include "ShaderCompiler.h"
#include "core/singleton.h"

namespace Helpers
{

inline void set_debug_object_name(IDXGIObject* obj, std::string_view const& name)
{
    ENSURE_HR(obj->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.data()));
}

inline void set_debug_object_name(ID3D11DeviceChild* res, std::string_view const& name)
{
    ENSURE_HR(res->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.data()));
}

} // namespace Helpers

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

// Public API to retrieve the currently initialized graphics data and common states
ENGINE_API GraphicsResourceHandle get_blend_state(BlendState blend_state);
ENGINE_API GraphicsResourceHandle get_rasterizer_state(RasterizerState rasterizer_state);
ENGINE_API GraphicsResourceHandle get_depth_stencil_state(DepthStencilState depth_stencil_state);
ENGINE_API GraphicsResourceHandle get_sampler_state(SamplerState sampler_state);

ENGINE_API std::shared_ptr<class Shader> get_error_shader_px();
ENGINE_API std::shared_ptr<class Shader> get_error_shader_vx();

template <typename T>
HRESULT set_debug_name(T* obj, std::string const& name)
{
    return obj->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(name.size()), name.data());
}

} // namespace Graphics
