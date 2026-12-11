#ifndef _COMMON_SCENE_H_
#define _COMMON_SCENE_H_
#include "Common.hlsl"

BIND_CB(Buffer_Global) cbuffer WorldConstants CB_SLOT(Buffer_Global)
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

BIND_CB(Buffer_Debug) cbuffer DebugCB CB_SLOT(Buffer_Debug)
{
	int g_VisualizeMode;
};

BIND_CB(Buffer_Model) cbuffer ModelConstants CB_SLOT(Buffer_Model)
{
	float4x4 g_World;
	float4x4 g_WorldView;
	float4x4 g_WorldViewProjection;

	// Mirrors ModelCB::object_id in Renderer.h. Written by the object id pass for mouse picking.
	uint g_ObjectId;
};

// Default Samplers
BIND_SAMPLER(Sampler_Linear) SamplerState g_all_linear_sampler SAMPLER_SLOT(Sampler_Linear);
BIND_SAMPLER(Sampler_Point) SamplerState g_point_sampler SAMPLER_SLOT(Sampler_Point);
BIND_SAMPLER(Sampler_ClampLinear) SamplerState g_SamplerLinearClamp SAMPLER_SLOT(Sampler_ClampLinear);
BIND_SAMPLER(Sampler_ClampPoint) SamplerState g_SamplerPointClamp SAMPLER_SLOT(Sampler_ClampPoint);

BIND_SRV(Texture_CSM) Texture2DArray<float> g_shadow_map SRV_SLOT(Texture_CSM); 
BIND_SRV(Texture_Depth) Texture2D<float>      g_depth SRV_SLOT(Texture_Depth);
BIND_SRV(Texture_Cube) TextureCube<float4>   g_cube SRV_SLOT(Texture_Cube);

BIND_SRV(Texture_Lights) StructuredBuffer<ProcessedLight> g_LocalLights SRV_SLOT(Texture_Lights);

BIND_SRV(Texture_ForwardPlusPerTileLightIndex) StructuredBuffer<uint> g_PerTileLightIndexBuffer SRV_SLOT(Texture_ForwardPlusPerTileLightIndex);
BIND_SRV(Texture_ForwardPlusTileInfo) StructuredBuffer<uint> g_PerTileInfo SRV_SLOT(Texture_ForwardPlusTileInfo);

#include "ForwardPlus.hlsl"

#endif // _COMMON_SCENE_H_