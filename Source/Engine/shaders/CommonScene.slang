
#include "CommonDefines.h"
__exported import Common;

// Bindings use the D5 slot map: CB b0-3 -> 0-3, SRV t0-15 -> 4-19, UAV u0-3 -> 20-23, sampler s0-3 -> 24-27.

[[vk::binding(0, 0)]] cbuffer WorldConstants
{
	float4x4 g_View;
	float4x4 g_InvView;
	float4x4 g_Projection;
	float4x4 g_InvProjection;
	float4x4 g_InvViewProjection;

	float4 g_ViewDirection;
	float4 g_ViewPosition;

	ViewportInfo g_Viewport;
	AmbientInfo g_Ambient;
	// Directional lights are packed into the world constant buffer
	DirectionalLightInfo g_Lights[MAX_DIRECTIONAL_LIGHTS]; 
	uint g_NumDirectionalLights; // Describes the number of directional lights
	uint g_NumLights; // Describes the number of local lights in the structured buffer

	uint g_NumTilesX; // Describes the number of tiles for F+ culling
};

[[vk::binding(1, 0)]] cbuffer DebugCB
{
	int g_VisualizeMode;
};

[[vk::binding(2, 0)]] cbuffer ModelConstants
{
	float4x4 g_World;
	float4x4 g_WorldView;
	float4x4 g_WorldViewProjection;

	// Mirrors ModelCB::object_id in Renderer.h. Written by the object id pass for mouse picking.
	uint g_ObjectId;
};

// Default Samplers (s0-3)
[[vk::binding(24, 0)]] SamplerState g_all_linear_sampler;
[[vk::binding(25, 0)]] SamplerState g_point_sampler;
[[vk::binding(26, 0)]] SamplerState g_SamplerLinearClamp;
[[vk::binding(27, 0)]] SamplerState g_SamplerPointClamp;

// Scene SRVs: t5 CSM, t6 depth, t7 cube, t8 lights, t9 F+ light index list, t10 F+ tile info
[[vk::binding(9, 0)]]  Texture2DArray<float> g_shadow_map;
[[vk::binding(10, 0)]] Texture2D<float>      g_depth;
[[vk::binding(11, 0)]] TextureCube<float4>   g_cube;

[[vk::binding(12, 0)]] StructuredBuffer<ProcessedLight> g_LocalLights;

[[vk::binding(13, 0)]] StructuredBuffer<uint> g_PerTileLightIndexBuffer;
[[vk::binding(14, 0)]] StructuredBuffer<uint> g_PerTileInfo;
