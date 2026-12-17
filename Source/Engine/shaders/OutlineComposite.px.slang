#include "CommonDefines.h"
import Outline;

// Draws the outline over the tone-mapped image (alpha blended, destination alpha untouched).
[[vk::binding(4, 0)]] [[vk::image_format("rg16ui")]] Texture2D<uint2> g_seeds;  // Jump flood result: nearest coverage pixel
[[vk::binding(5, 0)]] Texture2D<float2> g_mask;  // r = coverage, g = visible

[shader("pixel")]
float4 main(float4 pos : SV_Position) : SV_Target
{
	int2 pixel = int2(pos.xy);

	// The outline only goes around the selection, not over it
	if (g_mask.Load(int3(pixel, 0)).r > 0.5f)
	{
		discard;
	}

	uint2 seed = g_seeds.Load(int3(pixel, 0));
	if (seed.x == c_invalid_seed)
	{
		discard;
	}

	// Full strength up to g_Width pixels, then a 1 pixel soft edge
	float dist = distance(float2(seed), float2(pixel));
	float strength = saturate(g_Width + 1.0f - dist);
	if (strength <= 0.0f)
	{
		discard;
	}

	// Dull the outline where the nearest part of the selection is hidden behind other geometry
	bool visible = g_mask.Load(int3(seed, 0)).g > 0.5f;
	float4 colour = visible ? g_VisibleColour : g_OccludedColour;
	return float4(colour.rgb, colour.a * strength);
}
