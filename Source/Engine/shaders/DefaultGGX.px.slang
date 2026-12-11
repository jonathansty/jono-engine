#include "CommonDefines.h"
import Common;
import CommonScene;
import Lighting;

[[vk::binding(4, 0)]] Texture2D<float4> g_albedo;
[[vk::binding(5, 0)]] Texture2D<float4> g_metallic_roughness;
[[vk::binding(6, 0)]] Texture2D<float4> g_normal; 
[[vk::binding(7, 0)]] Texture2D<float4> g_ao; 
[[vk::binding(8, 0)]] Texture2D<float4> g_Emissive; 

struct MaterialData
{
	float4 albedo;
	float roughness;
	float metalness;
};

// CB b3 (binding 3) stores the per-material data
[[vk::binding(3, 0)]] cbuffer GlobalMaterialData
{
	MaterialData g_MaterialData;
}

Material EvaluateMaterial(VS_OUT vout)
{
	float2 uv = GetUV0(vout);

	Material material = CreateMaterial();

	float4 metallic_roughness = g_metallic_roughness.Sample(g_all_linear_sampler, uv);
	float3 albedo = g_albedo.Sample(g_all_linear_sampler, uv).rgb;
	float3 normals = g_normal.Sample(g_all_linear_sampler, uv).rgb * 2.0 - 1.0;
	float ao = g_ao.Sample(g_all_linear_sampler, uv).r;

	material.tangentNormal = normals;
	material.ao = ao;
	material.roughness = metallic_roughness.g;
	material.metalness = metallic_roughness.b;
	material.albedo = albedo.rgb;

	// material.F0 = lerp(float3(0.04, 0.04, 0.04), albedo.rgb, material.metalness);
	// material.albedo  = lerp(albedo.rgb, float3(0.0,0.0,0.0), material.metalness);

	return material;
}