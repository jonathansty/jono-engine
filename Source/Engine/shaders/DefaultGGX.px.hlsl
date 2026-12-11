#include "CommonScene.hlsl"
#include "Lighting.hlsl"

BIND_SRV(0) Texture2D<float4> g_albedo    				SRV_SLOT(0);
BIND_SRV(1) Texture2D<float4> g_metallic_roughness      SRV_SLOT(1);
BIND_SRV(2) Texture2D<float4> g_normal      			SRV_SLOT(2); 
BIND_SRV(3) Texture2D<float4> g_ao      				SRV_SLOT(3); 
BIND_SRV(4) Texture2D<float4> g_Emissive      		    SRV_SLOT(4); 

struct MaterialData
{
	float4 albedo;
	float roughness;
	float metalness;
};

// b1 used for storing per material data
BIND_CB(3) cbuffer GlobalMaterialData CB_SLOT(3)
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