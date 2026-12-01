#include "CommonScene.hlsl"
#include "Lighting.hlsl"

Texture2D<float4> g_Albedo    				: register(t0);
Texture2D<float4> g_MetallicRoughness      : register(t1);
Texture2D<float4> g_Normal      			: register(t2); 
Texture2D<float4> g_AO      				: register(t3); 
Texture2D<float4> g_Emissive      		    : register(t4); 

struct MaterialData
{
	float4 albedo;
	float roughness;
	float metalness;
};

// b1 used for storing per material data
cbuffer GlobalMaterialData : register(b3)
{
	MaterialData g_MaterialData;
}

Material EvaluateMaterial(VS_OUT vout)
{
	float2 uv = GetUV0(vout);

	Material material = CreateMaterial();

	float4 metallic_roughness = g_MetallicRoughness.Sample(g_SamplerLinear, uv);
	float3 albedo = g_Albedo.Sample(g_SamplerLinear, uv).rgb;
	float3 normals = g_Normal.Sample(g_SamplerLinear, uv).rgb * 2.0 - 1.0;
	float ao = g_AO.Sample(g_SamplerLinear, uv).r;

	material.tangentNormal = normals;
	material.ao = ao;
	material.roughness = metallic_roughness.g;
	material.metalness = metallic_roughness.b;
	material.albedo = albedo.rgb;

	// material.F0 = lerp(float3(0.04, 0.04, 0.04), albedo.rgb, material.metalness);
	// material.albedo  = lerp(albedo.rgb, float3(0.0,0.0,0.0), material.metalness);

	return material;
}