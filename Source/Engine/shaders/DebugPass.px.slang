#include "CommonDefines.h"
import Common;
import CommonScene;
import ForwardPlus;
import Lighting;

#define VisualizeMode_Default 0
#define VisualizeMode_Albedo 1 
#define VisualizeMode_Roughness 2 
#define VisualizeMode_Metalness 3 
#define VisualizeMode_Normals 4 
#define VisualizeMode_AO 5
#define VisualizeMode_WorldNormal 6
#define VisualizeMode_VertexColour 7
#define VisualizeMode_UV 8
#define VisualizeMode_Lighting 9
#define VisualizeMode_ForwardPlusDebug 10

[shader("pixel")]
float4 main(VS_OUT vout) : SV_Target
{
	SetupGlobals(vout);

	float2 uv = GetUV0(vout);

	Material material = EvaluateMaterial(vout);
	float3 output = (float3)0.0;

	if (g_VisualizeMode == VisualizeMode_VertexColour) 
	{
		output = GetColour0(vout).rgb;
	}
	else if (g_VisualizeMode == VisualizeMode_Albedo)
	{
		output = material.albedo;
	}
	else if (g_VisualizeMode == VisualizeMode_Normals)
	{
		output = (material.tangentNormal * 0.5f) + 0.5f;
	}
	else if (g_VisualizeMode == VisualizeMode_Roughness)
	{
		output = material.roughness;
	}
	else if (g_VisualizeMode == VisualizeMode_Metalness)
	{
		output = material.metalness;
	}
	else if (g_VisualizeMode == VisualizeMode_WorldNormal)
	{
		// Transform our tangent normal into world space
		float3 normal = normalize(GetWorldNormal(vout)).xyz;
#ifdef _USE_TANGENTS
		float3 tangent = normalize(GetWorldTangent(vout).xyz);
		float3 bitangent = normalize(GetWorldBitangent(vout).xyz);
		float3x3 TBN = float3x3(
			tangent.xyz,
			bitangent.xyz,
			normal.xyz
		);

		normal = mul(material.tangentNormal, TBN);
#endif
		output = (normal *0.5f) + 0.5f;
		output = normal;
	}
	else if (g_VisualizeMode == VisualizeMode_AO)
	{
		output = material.ao;
	}
	else if(g_VisualizeMode == VisualizeMode_UV)
	{
		output = float3(uv.xy, 0.0f);
	}
	else if(g_VisualizeMode == VisualizeMode_Lighting)
	{
		material.albedo = float3(1.0f,1.0f,1.0f);
		material.metalness = 0.0;
		output = EvaluateLighting(material, vout).rgb;
	}
	else if(g_VisualizeMode == VisualizeMode_ForwardPlusDebug)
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