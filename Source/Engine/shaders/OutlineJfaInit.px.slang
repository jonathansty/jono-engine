#include "CommonDefines.h"
import Outline;

// Jump flood init: covered pixels are their own seed, everything else starts without one.
[[vk::binding(4, 0)]] Texture2D<float2> g_mask;

[shader("pixel")]
uint2 main(float4 pos : SV_Position) : SV_Target
{
	uint2 pixel = uint2(pos.xy);
	return g_mask.Load(int3(pixel, 0)).r > 0.5f ? pixel : uint2(c_invalid_seed, c_invalid_seed);
}
