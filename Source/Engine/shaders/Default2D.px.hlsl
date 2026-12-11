#include "Common.hlsl"

BIND_SRV(0) Texture2D<float4> Bitmap SRV_SLOT(0);

BIND_SAMPLER(0) SamplerState LinearSampler SAMPLER_SLOT(0);

float4 main(float4 pos : SV_Position,float4 colour : COLOR0, float2 uv : TEXCOORD0) : SV_Target 
{
	g_ScreenPosition = pos.xy;

	float4 col = Bitmap.Sample(LinearSampler, uv.xy);

	clip(col.a);
	return col * colour;
}