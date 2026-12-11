#include "CommonDefines.h"
import Common;
import CommonScene;
import Lighting;

struct MaterialData
{
	float3 albedo;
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
	Material material = CreateMaterial();
	material.tangentNormal = float3(0.0f,0.0f,1.0f);
	material.ao = 1.0f;
	material.roughness = g_MaterialData.roughness;
	material.metalness = g_MaterialData.metalness;
	material.albedo = g_MaterialData.albedo;
	material.F0 = float3(0.04, 0.04, 0.04);
	return material;
}