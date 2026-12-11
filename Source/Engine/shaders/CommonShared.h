#ifndef _COMMON_H_
#define _COMMON_H_

#define MAX_DIRECTIONAL_LIGHTS 1
#define MAX_CASCADES 4

#define Buffer_Global 0
#define Buffer_Debug 1
#define Buffer_Model 2
#define Buffer_Material 3

#define Texture_MaterialSlotStart 0
#define Texture_MaterialSlotEnd 5
#define Texture_CSM Texture_MaterialSlotEnd
#define Texture_Depth 6
#define Texture_Cube 7
#define Texture_Lights 8
#define Texture_ForwardPlusPerTileLightIndex 9
#define Texture_ForwardPlusTileInfo 10

#define Sampler_Linear 0
#define Sampler_Point 1
#define Sampler_ClampLinear 2
#define Sampler_ClampPoint 3

#define LIGHT_TYPE_POINT 0x1
#define LIGHT_TYPE_SPOT 0x2

#define FPLUS_TILE_RES 16
#define FPLUS_NUM_THREADS_X FPLUS_TILE_RES
#define FPLUS_NUM_THREADS_Y FPLUS_TILE_RES
#define FPLUS_NUM_THREADS_PER_TILE FPLUS_NUM_THREADS_X* FPLUS_NUM_THREADS_Y
#define FPLUS_MAX_NUM_LIGHTS_PER_TILE 200

// Explicit Vulkan binding helpers. Placed BEFORE a declaration. The slot is the D3D register number;
// each resource class gets its own range of set 0 bindings. FXC and C++ ignore them.
#define VK_BINDING_OFFSET_CB 0
#define VK_BINDING_OFFSET_SRV 4
#define VK_BINDING_OFFSET_UAV 20
#define VK_BINDING_OFFSET_SAMPLER 24
#ifdef __SLANG__
#define BIND_CB(slot) [[vk::binding((slot) + VK_BINDING_OFFSET_CB, 0)]]
#define BIND_SRV(slot) [[vk::binding((slot) + VK_BINDING_OFFSET_SRV, 0)]]
#define BIND_UAV(slot) [[vk::binding((slot) + VK_BINDING_OFFSET_UAV, 0)]]
#define BIND_SAMPLER(slot) [[vk::binding((slot) + VK_BINDING_OFFSET_SAMPLER, 0)]]
#else
#define BIND_CB(slot)
#define BIND_SRV(slot)
#define BIND_UAV(slot)
#define BIND_SAMPLER(slot)
#endif

// Explicit Vulkan vertex input location. The location is the VertexLayoutFlags bit index
// (Position 0, Normal 1, Tangent0-3 2-5, UV0-3 6-9, Colour0-3 10-13). FXC and C++ ignore it.
#ifdef __SLANG__
#define VK_LOCATION(n) [[vk::location(n)]]
#else
#define VK_LOCATION(n)
#endif

// D3D register suffixes (FXC only; Slang uses the BIND_* attributes above instead).
// The macros include the leading ':' so they can expand to nothing. Use as `cbuffer Foo CB_SLOT(Buffer_Global)`.
// Two levels so named slots (e.g. Buffer_Global) expand to their number before token pasting.
#ifdef __SLANG__
#define CB_SLOT(x)
#define SRV_SLOT(x)
#define UAV_SLOT(x)
#define SAMPLER_SLOT(x)
#else
#define REGISTER_PASTE_(prefix, x) : register(prefix##x)
#define REGISTER_(prefix, x) REGISTER_PASTE_(prefix, x)
#define CB_SLOT(x) REGISTER_(b, x)
#define SRV_SLOT(x) REGISTER_(t, x)
#define UAV_SLOT(x) REGISTER_(u, x)
#define SAMPLER_SLOT(x) REGISTER_(s, x)
#endif

// Define type overrides for both C++ and hlsl
#ifdef __cplusplus
#include "graphics/ShaderTypes.h"
#define vec3 Shaders::float3
#define vec4 Shaders::float4
#define mat4x4 Shaders::float4x4
// HLSL spelling of u32 so shared structs can use `uint` in both languages
using uint = unsigned int;
#else // __cplusplus
#define f32 float
#define vec3 float3
#define vec4 float4
#define mat4x4 float4x4
#endif // !__cplusplus

struct AmbientInfo
{
    vec4 ambient;
};
struct DirectionalLightInfo
{
    vec4 colour;
    vec4 direction;
    mat4x4 light_space;

    mat4x4 cascade[MAX_CASCADES];
    // x: view depth where the cascade ends, y: world-space size of one shadow map texel, zw: unused
    vec4 cascade_distance[MAX_CASCADES];

    int num_cascades;
    f32 shadow_normal_offset; // Normal offset in shadow map texels (see Shadows.hlsl)
    int pad1;
    int pad2;
};

struct ViewportInfo
{
    float half_width;
    float half_height;
    float top_left_x;
    float top_left_y;
    float min_depth;
    float max_depth;
};

struct ProcessedLight
{
    vec3 position;
    uint flags;

    vec3 color;
    f32 range;

    vec3 direction;
    f32 cone;
    f32 outer_cone;
};

#endif // _COMMON_H_