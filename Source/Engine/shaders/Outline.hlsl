#include "CommonShared.h"
#ifndef OUTLINE_HLSL
#define OUTLINE_HLSL

// Shared by the selection outline passes (Renderer::draw_outline_mask_pass / draw_outline_composite).

// Mirrors Graphics::OutlineCB in Renderer.h. Keep the field order and padding in sync.
BIND_CB(0) cbuffer OutlineConstants CB_SLOT(0)
{
	uint2 g_ViewportSize; // Rendered part of the targets, in pixels
	uint g_JumpStep;      // Jump flood neighbour offset for the current step
	float g_Width;        // Outline width in pixels

	float4 g_VisibleColour;
	float4 g_OccludedColour;
};

// Seed value for "no coverage pixel found yet". Viewports are far smaller than 65535 pixels.
static const uint c_invalid_seed = 0xFFFF;

#endif
