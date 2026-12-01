#ifndef COMMON_SCENE_HLSL
#define COMMON_SCENE_HLSL
#include "Common.hlsl"

cbuffer WorldConstants : CB_SLOT(BUFFER_GLOBAL)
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
	unsigned int g_NumDirectionalLights; // Describes the number of directional lights
	unsigned int g_NumLights; // Describes the number of local lights in the structured buffer

	uint g_NumTilesX; // Describes the number of tiles for F+ culling
};

cbuffer DebugCB : CB_SLOT(BUFFER_DEBUG)
{
	int g_VisualizeMode;
};

cbuffer ModelConstants : CB_SLOT(BUFFER_MODEL)
{
	float4x4 g_World;
	float4x4 g_WorldView;
	float4x4 g_WorldViewProjection;
};

// Default Samplers
SamplerState g_SamplerLinear : SAMPLER_SLOT(SAMPLER_LINEAR);
SamplerState g_SamplerPoint : SAMPLER_SLOT(SAMPLER_POINT);
SamplerState g_SamplerLinearClamp : SAMPLER_SLOT(SAMPLER_CLAMP_LINEAR);
SamplerState g_SamplerPointClamp : SAMPLER_SLOT(SAMPLER_CLAMP_POINT);

Texture2DArray<float> g_ShadowMap : SRV_SLOT(TEXTURE_CSM); 
Texture2D<float>      g_Depth : SRV_SLOT(TEXTURE_DEPTH);
TextureCube<float4>   g_Cube : SRV_SLOT(TEXTURE_CUBE);

StructuredBuffer<ProcessedLight> g_LocalLights : SRV_SLOT(TEXTURE_LIGHTS);

Buffer<uint> g_PerTileLightIndexBuffer : SRV_SLOT(TEXTURE_FORWARD_PLUS_PER_TILE_LIGHT_INDEX);
Buffer<uint> g_PerTileInfo : SRV_SLOT(TEXTURE_FORWARD_PLUS_TILE_INFO);

#include "ForwardPlus.hlsl"

#endif // COMMON_SCENE_HLSL