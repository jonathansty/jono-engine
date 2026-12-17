#ifndef _COMMON_DEFINES_H_
#define _COMMON_DEFINES_H_

// Constants and slot numbers only (no types), so Slang modules can include this without
// re-declaring the structs from CommonShared.h (which only Common.slang includes).
// Included by CommonShared.h, so C++ sees them too.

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

// LIGHTING_MODEL is a per-material define passed on the command line (see MaterialResource.cpp).
// These live here, not in Common.slang: macros do not cross Slang modules, and Lighting.slang
// compares LIGHTING_MODEL against them.
#define LIGHTING_MODEL_BLINN_PHONG 1
#define LIGHTING_MODEL_PHONG 2
#define LIGHTING_MODEL_PBR 3

#define LIGHT_TYPE_POINT 0x1
#define LIGHT_TYPE_SPOT 0x2

#define FPLUS_TILE_RES 16
#define FPLUS_NUM_THREADS_X FPLUS_TILE_RES
#define FPLUS_NUM_THREADS_Y FPLUS_TILE_RES
#define FPLUS_NUM_THREADS_PER_TILE FPLUS_NUM_THREADS_X* FPLUS_NUM_THREADS_Y
#define FPLUS_MAX_NUM_LIGHTS_PER_TILE 200

// Vulkan set 0 binding map (decision D5). Shaders use [[vk::binding(n, 0)]] directly with the final
// numbers; the logical slots above are what the C++ side binds by. Each resource class gets its own
// range: binding = slot + offset.
//   CB b0-3 -> 0-3, SRV t0-15 -> 4-19, UAV u0-3 -> 20-23, sampler s0-3 -> 24-27.
#define VK_BINDING_OFFSET_CB 0
#define VK_BINDING_OFFSET_SRV 4
#define VK_BINDING_OFFSET_UAV 20
#define VK_BINDING_OFFSET_SAMPLER 24

#endif // _COMMON_DEFINES_H_
