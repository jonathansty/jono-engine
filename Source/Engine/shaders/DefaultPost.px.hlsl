Texture2D<float4>      g_SceneColor : register(t0);

cbuffer ShaderConsts : register(b0) 
{
	float2 g_WindowSize;
};

// Default Samplers
SamplerState g_SamplerLinear : register(s0);
SamplerState g_SamplerPoint : register(s1);

float Grayscale(float3 rgb)
{
	return rgb.r * 0.299 + rgb.g * 0.587 + rgb.b * 0.114;
}

float3 ACESFilm(float3 x)
{
	float a = 2.51f;
	float b = 0.03f;
	float c = 2.43f;
	float d = 0.59f;
	float e = 0.14f;
	return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target 
{
	float2 scaled_pos = pos.xy / g_WindowSize;

	float3 world_colour = g_SceneColor.Sample(g_SamplerPoint, scaled_pos).rgb;
	float3 gray_scale_colour = Grayscale(world_colour.rgb).rrr;

	float3 final = lerp(world_colour, gray_scale_colour, 0.0f);

	// Tone map linear HDR to [0, 1] and encode to sRGB for UNORM display output
	final = ACESFilm(max(final, 0.0f));
	final = pow(final, 1.0f / 2.2f);
	return float4(final, 1.0f);
}