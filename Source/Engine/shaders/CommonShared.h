#ifndef COMMON_SHARED_H
#define COMMON_SHARED_H

#define MAX_DIRECTIONAL_LIGHTS 1
#define MAX_CASCADES 4

#define BUFFER_GLOBAL 0
#define BUFFER_DEBUG 1
#define BUFFER_MODEL 2
#define BUFFER_MATERIAL 3

#define TEXTURE_MATERIAL_SLOT_START 0
#define TEXTURE_MATERIAL_SLOT_END 5
#define TEXTURE_CSM TEXTURE_MATERIAL_SLOT_END
#define TEXTURE_DEPTH 6
#define TEXTURE_CUBE 7
#define TEXTURE_LIGHTS 8
#define TEXTURE_FORWARD_PLUS_PER_TILE_LIGHT_INDEX 9
#define TEXTURE_FORWARD_PLUS_TILE_INFO 10

#define SAMPLER_LINEAR 0
#define SAMPLER_POINT 1
#define SAMPLER_CLAMP_LINEAR 2
#define SAMPLER_CLAMP_POINT 3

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
    vec4 cascade_distance[MAX_CASCADES];

    int num_cascades;
    int pad0;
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

#endif // COMMON_SHARED_H