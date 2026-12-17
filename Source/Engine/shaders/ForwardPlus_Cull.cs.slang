#include "CommonDefines.h"
import Common;

[[vk::binding(0, 0)]] cbuffer Data
{
	float4x4 g_ProjectionInv;
	float4x4 g_View;

	int g_NumTilesX;
	int g_NumTilesY;
	int g_NumberOfLights;
	int g_Pad0;
}


groupshared uint ldsZMax;
groupshared uint ldsZMin;
groupshared uint ldsLightIdxCounterA; // Reset by thread 0 in CullLights
groupshared uint ldsLightIdx[FPLUS_MAX_NUM_LIGHTS_PER_TILE];

struct Frustum
{
	float4 planes[6];
};


[[vk::binding(4, 0)]] StructuredBuffer<ProcessedLight> g_LocalLights;
[[vk::binding(5, 0)]] Texture2D<float> g_depth;

[[vk::binding(20, 0)]] RWStructuredBuffer<uint> g_PerTileLightIndexBuffer;
[[vk::binding(21, 0)]] RWStructuredBuffer<uint> g_PerTileInfo;

float4 CreatePlaneEquation(float4 b, float4 c)
{
	float4 n;
	// normalize(cross(b.xyz-a.xyz, c.xyz-a.xyz)), "a" == origin
	n.xyz = normalize(cross(b.xyz, c.xyz));
	
	// -(n dot a), "a" == origin
	n.w = 0;
	return n;
}

float GetSignedDistanceFromPlane(float4 p, float4 eqn)
{
    // Optional: dot( eqn.xyz, p.xyz ) + eqn.w, , except we know eqn.w is zero 
    // (see CreatePlaneEquation above)
	return dot(eqn.xyz, p.xyz) + eqn.w;
}

void CullLights(in uint3 dispatchThreadID, in uint thread_index,  uint3 groupID)
{
	// First thread of the group is the one who does all the setup
	if(thread_index == 0)
	{
		ldsZMin = 0x7f7fffff;
		ldsZMax = 0;
		ldsLightIdxCounterA = 0;
	}

	// Calculate the frustum
	float4 frustumEqn[4];
	{
		uint x0 = FPLUS_TILE_RES*groupID.x; 
		uint y0 = FPLUS_TILE_RES*groupID.y; 
		uint x1 = FPLUS_TILE_RES*(groupID.x+1);
		uint y1 = FPLUS_TILE_RES*(groupID.y+1);

		uint windowWidth = FPLUS_TILE_RES * g_NumTilesX;
		uint windowHeight = FPLUS_TILE_RES * g_NumTilesY;

		// Creates the 4 frustum corners (far plane), we are converting to view space and assume the origin is where we start to create our frustum planes. This is possible
		// because we will be using minZ/maxZ from the depth buffer
		float4 frustum[4];
		frustum[0] = ConvertProjToView(g_ProjectionInv, float4( (x0/(float)windowWidth) * 2.f - 1.f, (y0/(float)windowHeight) * 2.f - 1.f, 1.0f, 1.0f) );
		frustum[1] = ConvertProjToView(g_ProjectionInv, float4( (x1/(float)windowWidth) * 2.f - 1.f, (y0/(float)windowHeight) * 2.f - 1.f, 1.0f, 1.0f) );
		frustum[2] = ConvertProjToView(g_ProjectionInv, float4( (x1/(float)windowWidth) * 2.f - 1.f, (y1/(float)windowHeight) * 2.f - 1.f, 1.0f, 1.0f) );
		frustum[3] = ConvertProjToView(g_ProjectionInv, float4( (x0/(float)windowWidth) * 2.f - 1.f, (y1/(float)windowHeight) * 2.f - 1.f, 1.0f, 1.0f) );

		for(uint i = 0; i < 4; ++i)
		{
			frustumEqn[i] = CreatePlaneEquation(frustum[i], frustum[(i+1) & 3]);
		}
	}
	GroupMemoryBarrierWithGroupSync();

	// Calculate the min/max depth for each tile using LDS and memory barriers
	{
		uint depthWidth = 1;
		uint depthHeight = 1;
		g_depth.GetDimensions(depthWidth, depthHeight);
		uint2 depthCoord = min(dispatchThreadID.xy, uint2(max(depthWidth, 1u) - 1u, max(depthHeight, 1u) - 1u));
		float opaqueDepth = g_depth.Load(uint3(depthCoord, 0)).x;
		float z = ConvertProjDepthToView(g_ProjectionInv, opaqueDepth);
		uint zAsUint = asuint(z);

		InterlockedMax(ldsZMax, zAsUint);
		InterlockedMin(ldsZMin, zAsUint);
	}
	GroupMemoryBarrierWithGroupSync();


	float maxZ = asfloat(ldsZMax);
	float minZ = asfloat(ldsZMin);

 #if 0
	if(thread_index == 0)
	{
		for(uint i = 0; i < g_NumberOfLights; i += 1)
		{
			float4 center = float4(g_LocalLights[i].position, 1.0f);
			float r = g_LocalLights[i].range;

			// Convert the center into view space to do culling
			center.xyz = mul(float4(center.xyz, 1.0f), g_View).xyz;

			//	#TODO: Fix light frustum and calculation
			// if( (GetSignedDistanceFromPlane(center, frustumEqn[0]) < r) &&
			// 	(GetSignedDistanceFromPlane(center, frustumEqn[1]) < r) &&
			// 	(GetSignedDistanceFromPlane(center, frustumEqn[2]) < r) &&
			// 	(GetSignedDistanceFromPlane(center, frustumEqn[3]) < r) )

			// if(i < FPLUS_MAX_NUM_LIGHTS_PER_TILE)
			{
				ldsLightIdx[i] = i;
			}
			// {
			// 	// If light is in depth range
			// 	// if( center.z + r > minZ
			// 	//  || center.z - r < maxZ)
			// 	{
			// 		uint dstIdx = 0;
			// 		InterlockedAdd(ldsLightIdxCounterA, 1, dstIdx);
			// 		ldsLightIdx[dstIdx] = i;
			// 	}
			// }
		}
		ldsLightIdxCounterA = min((uint)FPLUS_MAX_NUM_LIGHTS_PER_TILE,g_NumberOfLights);
	}
#endif

	for (uint i = thread_index; i < (uint)g_NumberOfLights; i += FPLUS_NUM_THREADS_PER_TILE)
	{
		float4 center = float4(g_LocalLights[i].position, 1.0f);
		float r = g_LocalLights[i].range;
		if (r <= 0.0f)
		{
			continue;
		}

		// Convert the center into view space (column-major Slang convention: mul(matrix, vector))
		center.xyz = mul(g_View, float4(center.xyz, 1.0f)).xyz;

		// #TODO: Fix light frustum and depth range culling (kept conservative as in D3D11)
		uint dstIdx = 0;
		InterlockedAdd(ldsLightIdxCounterA, 1, dstIdx);
		if (dstIdx < FPLUS_MAX_NUM_LIGHTS_PER_TILE)
		{
			ldsLightIdx[dstIdx] = i;
		}
	}

	GroupMemoryBarrierWithGroupSync();
}

[shader("compute")]
[numthreads(FPLUS_NUM_THREADS_X,FPLUS_NUM_THREADS_Y,1)]
void main(uint3 dispatchThreadID : SV_DispatchThreadID, uint3 localIdx : SV_GroupThreadID, uint3 groupID : SV_GroupID) 
{
	// Flatten to a 1D ID
	uint localIdxFlattened = localIdx.x + localIdx.y * FPLUS_NUM_THREADS_X;

	// 2: Frustum cull all the lights locally for this tile
	CullLights(dispatchThreadID, localIdxFlattened, groupID);

	// Write out all lights
	{
		uint tileIdx = groupID.x + groupID.y * g_NumTilesX;
		uint startIndex = FPLUS_MAX_NUM_LIGHTS_PER_TILE * tileIdx;
		uint lightCount = min(ldsLightIdxCounterA, (uint)FPLUS_MAX_NUM_LIGHTS_PER_TILE);

		for (uint i = localIdxFlattened; i < lightCount; i += FPLUS_NUM_THREADS_PER_TILE)
		{
			g_PerTileLightIndexBuffer[startIndex + i] = ldsLightIdx[i];
		}

		// First uint contains how many lights were in the tile
		if (localIdxFlattened == 0)
		{
			g_PerTileInfo[tileIdx] = lightCount;
		}
	}
}