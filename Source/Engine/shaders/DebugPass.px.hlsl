#include "CommonScene.hlsl"
#include "Lighting.hlsl"

#define VISUALIZE_MODE_DEFAULT 0
#define VISUALIZE_MODE_ALBEDO 1 
#define VISUALIZE_MODE_ROUGHNESS 2 
#define VISUALIZE_MODE_METALNESS 3 
#define VISUALIZE_MODE_NORMALS 4 
#define VISUALIZE_MODE_AO 5
#define VISUALIZE_MODE_WORLD_NORMAL 6
#define VISUALIZE_MODE_VERTEX_COLOUR 7
#define VISUALIZE_MODE_UV 8
#define VISUALIZE_MODE_LIGHTING 9
#define VISUALIZE_MODE_FORWARD_PLUS_DEBUG 10

float4 main(VS_OUT vout) : SV_Target
{
	SetupGlobals(vout);

	float2 uv = GetUV0(vout);

	Material material = EvaluateMaterial(vout);
	float3 output = (float3)0.0;

	if (g_VisualizeMode == VISUALIZE_MODE_VERTEX_COLOUR) 
	{
		output = GetColour0(vout).rgb;
	}
	else if (g_VisualizeMode == VISUALIZE_MODE_ALBEDO)
	{
		output = material.albedo;
	}
	else if (g_VisualizeMode == VISUALIZE_MODE_NORMALS)
	{
		output = (material.tangentNormal * 0.5f) + 0.5f;
	}
	else if (g_VisualizeMode == VISUALIZE_MODE_ROUGHNESS)
	{
		output = material.roughness;
	}
	else if (g_VisualizeMode == VISUALIZE_MODE_METALNESS)
	{
		output = material.metalness;
	}
	else if (g_VisualizeMode == VISUALIZE_MODE_WORLD_NORMAL)
	{
		// Transform our tangent normal into world space
		float3 normal = normalize(GetWorldNormal(vout)).xyz;
#ifdef _USE_TANGENTS
		float3 tangent = normalize(GetWorldTangent(vout));
		float3 bitangent = normalize(GetWorldBitangent(vout));
		float3x3 TBN = float3x3(
			tangent.xyz,
			bitangent.xyz,
			normal.xyz
		);

		normal = mul(float4(material.tangentNormal, 0.0f), TBN).xyz;
#endif
		output = (normal *0.5f) + 0.5f;
		output = normal;
	}
	else if (g_VisualizeMode == VISUALIZE_MODE_AO)
	{
		output = material.ao;
	}
	else if(g_VisualizeMode == VISUALIZE_MODE_UV)
	{
		output = float3(uv.xy, 0.0f);
	}
	else if(g_VisualizeMode == VISUALIZE_MODE_LIGHTING)
	{
		material.albedo = float3(1.0f,1.0f,1.0f);
		material.metalness = 0.0;
		output = EvaluateLighting(material, vout);
	}
	else if(g_VisualizeMode == VISUALIZE_MODE_FORWARD_PLUS_DEBUG)
	{
		uint numLights = 0;
		uint firstLightIdx = 0;
		
		// Output the tile pos x and y to verify the grid calculations
		// output = float3((GetTilePos(g_ScreenPosition).x % 15) / 15.0f ,(GetTilePos(g_ScreenPosition).y % 15.0f) / 15.0f , 0.0f);

		GetLightListInfo(g_PerTileInfo, numLights, firstLightIdx);
		output = float3(firstLightIdx, firstLightIdx, firstLightIdx) / FPLUS_MAX_NUM_LIGHTS_PER_TILE;
	}
	

	return float4(output, 1.0);
}