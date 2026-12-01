#include "Common.hlsl"

Texture2D<float4> g_Bitmap : register(t0);

SamplerState g_SamplerLinear : register(s0);

float4 main(float4 pos : SV_Position,float4 colour : COLOR0, float2 uv : TEXCOORD0) : SV_Target 
{
	g_ScreenPosition = pos;

	float4 col = g_Bitmap.Sample(g_SamplerLinear, uv.xy);

	clip(col.a);
	return col * colour;
}