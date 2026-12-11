#include "CommonShared.h"
#include "Outline.hlsl"

// Jump flood init: covered pixels are their own seed, everything else starts without one.
BIND_SRV(0) Texture2D<float2> g_mask SRV_SLOT(0);

uint2 main(float4 pos : SV_Position) : SV_Target
{
	uint2 pixel = uint2(pos.xy);
	return g_mask.Load(int3(pixel, 0)).r > 0.5f ? pixel : uint2(c_invalid_seed, c_invalid_seed);
}
