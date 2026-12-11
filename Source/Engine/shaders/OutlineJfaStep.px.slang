#include "CommonDefines.h"
import Outline;

// One jump flood step: look at the 3x3 neighbours g_JumpStep pixels away and keep the nearest seed.
[[vk::binding(4, 0)]] [[vk::image_format("rg16ui")]] Texture2D<uint2> g_seeds;

[shader("pixel")]
uint2 main(float4 pos : SV_Position) : SV_Target
{
	int2 pixel = int2(pos.xy);

	uint2 best_seed = uint2(c_invalid_seed, c_invalid_seed);
	float best_dist_sq = 3.4e38f;

	[unroll]
	for (int y = -1; y <= 1; ++y)
	{
		[unroll]
		for (int x = -1; x <= 1; ++x)
		{
			int2 neighbour = pixel + int2(x, y) * int(g_JumpStep);
			if (any(neighbour < 0) || any(neighbour >= int2(g_ViewportSize)))
			{
				continue;
			}

			uint2 seed = g_seeds.Load(int3(neighbour, 0));
			if (seed.x == c_invalid_seed)
			{
				continue;
			}

			float2 delta = float2(seed) - float2(pixel);
			float dist_sq = dot(delta, delta);
			if (dist_sq < best_dist_sq)
			{
				best_dist_sq = dist_sq;
				best_seed = seed;
			}
		}
	}

	return best_seed;
}
