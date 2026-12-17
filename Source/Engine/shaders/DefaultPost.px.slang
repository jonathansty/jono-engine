[[vk::binding(4, 0)]] Texture2D<float4> g_world;

[[vk::binding(0, 0)]] cbuffer ShaderConsts
{
	float2 g_WindowSize;
};

// Default Samplers
[[vk::binding(24, 0)]] SamplerState g_all_linear_sampler;
[[vk::binding(25, 0)]] SamplerState g_point_sampler;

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

[shader("pixel")]
float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target 
{
	float2 scaled_pos = pos.xy / g_WindowSize;

	float3 world_colour = g_world.Sample(g_point_sampler, scaled_pos).rgb;
	float3 gray_scale_colour = Grayscale(world_colour.rgb).rrr;

	float3 final = lerp(world_colour, gray_scale_colour, 0.0f);

	// Tone map linear HDR to [0, 1]; m_sdr_target is R8G8B8A8Srgb so hardware encodes linear -> sRGB
	// on write and decodes sRGB -> linear when ImGui samples it onto the B8G8R8A8Srgb swapchain.
	final = ACESFilm(max(final, 0.0f));
	return float4(final, 1.0f);
}