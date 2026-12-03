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

// Define type overrides for both C++ and hlsl
#ifdef __cplusplus
#include "graphics/ShaderTypes.h"
#define vec3 Shaders::float3
#define vec4 Shaders::float4
#define mat4x4 Shaders::float4x4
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
    unsigned int flags;

    vec3 color;
    f32 range;

    vec3 direction;
    f32 cone;
    f32 outer_cone;
};

#endif // _COMMON_H_