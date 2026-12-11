#include "CommonShared.h"
 struct VS_IN
 {
	VK_LOCATION(0) float2 pos : POSITION0;
	VK_LOCATION(1) float2 uv : TEXCOORD0;
 };

 struct VS_OUT
 {
	 float4 pos : SV_Position;
	 float4 colour : COLOR0;
	 float2 uv : TEXCOORD0;
 };

 BIND_CB(0) cbuffer DrawData CB_SLOT(0)
 {
	float4x4 g_Proj;
	float4 g_Color;
 }

VS_OUT main(VS_IN vsIn)
{
	VS_OUT vout = (VS_OUT)(0);
	vout.uv = vsIn.uv;
	
	float4 position = float4(vsIn.pos, 0.5f, 1.0f);
	vout.pos =  mul(g_Proj, position);
	vout.colour = g_Color;
	return vout;
}