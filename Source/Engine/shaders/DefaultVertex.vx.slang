#include "CommonDefines.h"
import Common;
import CommonScene;

[shader("vertex")]
VS_OUT main(VS_IN vin)
{
	VS_OUT vout = (VS_OUT)(0);

	vout.position = mul(g_WorldViewProjection, float4(vin.position,1.0));

#ifndef DEPTH_ONLY

#ifdef _USE_COLOUR
	vout.colour = vin.colour;
#endif

#ifdef _USE_UV0
	vout.uv0 = vin.uv0;
#endif

	vout.worldPosition  = mul(g_World, float4(vin.position, 1.0));
	vout.viewPosition   = mul(g_WorldView, float4(vin.position, 1.0));

	vout.normal 		= float4(vin.normal.xyz, 1.0);
	vout.viewNormal     = mul(g_WorldView, float4(vin.normal.xyz, 0.0));
	vout.worldNormal    = mul(g_World, float4(vin.normal.xyz, 0.0));

#ifdef _USE_TANGENTS
	vout.worldTangent   = mul(g_World, float4(vin.tangent.xyz, 0.0f));
	vout.worldBitangent = mul(g_World, float4(vin.bitangent.xyz, 0.0f));
#endif
#endif

	return vout;
}
