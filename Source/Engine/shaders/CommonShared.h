#ifndef _COMMON_H_
#define _COMMON_H_

#include "CommonDefines.h"

// Define type overrides for both C++ and Slang
#ifdef __cplusplus
#include "graphics/ShaderTypes.h"
#define vec3 Shaders::float3
#define vec4 Shaders::float4
#define mat4x4 Shaders::float4x4
// Slang spelling of u32 so shared structs can use `uint` in both languages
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
    f32 shadow_normal_offset; // Normal offset in shadow map texels (see Shadows.slang)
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
    f32 pad0;
    f32 pad1;
    f32 pad2;
};

#endif // _COMMON_H_