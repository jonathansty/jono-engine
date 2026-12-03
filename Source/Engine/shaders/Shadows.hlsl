#pragma once

// #define DEBUG_SHADOW

uint compute_shadow_cascade(float depth, in DirectionalLightInfo info)
{
	// Calculate the layer based on the view position depth
	uint layer = max(info.num_cascades, 1) - 1;
	for (uint j = 0; j < (uint)info.num_cascades; ++j)
	{
		if (depth < info.cascade_distance[j].x)
		{
			layer = j;
			break;
		}
	}

	return layer;
}

float3 get_viewport_pos(float3 projection)
{
	float X = (projection.x + 1) * g_Viewport.half_width + g_Viewport.top_left_x;
	float Y = (1 - projection.y) * g_Viewport.half_height + g_Viewport.top_left_y;
	float Z = g_Viewport.min_depth + projection.z * (g_Viewport.max_depth - g_Viewport.min_depth);
	return float3(X, Y, Z);
}

float3 get_clip_pos(float3 projection)
{
	float X = (projection.x + 1) * g_Viewport.half_width + g_Viewport.top_left_x;
	float Y = (1 - projection.y) * g_Viewport.half_height + g_Viewport.top_left_y;
	float Z = g_Viewport.min_depth + projection.z * (g_Viewport.max_depth - g_Viewport.min_depth);
	return float3(X, Y, Z);
}

float3 Unproject(float3 pos)
{
	float4 r = mul(g_InvProjection, float4(pos,1.0));
	return r.xyz / r.w;
}

float4 get_cascade_debug_color(uint index)
{
	float3 colors[4] = {
		float3(1.0f,0.0f,0.0f),
		float3(0.0f,1.0f,0.0f),
		float3(0.0f,0.0f,1.0f),
		float3(1.0f,0.0f,1.0f)
	};
	return float4(colors[index], 1.0);
}

float3 map_projected_to_uv(float3 projected_coords)
{
	float3 result = projected_coords;
	result.x = ((result.x)*0.5) + 0.5;
	result.y = ((result.y)*-0.5) + 0.5;
	return result;
}

// Shadow acne and how it is avoided here
//
// The shadow map stores one depth per texel, but a texel covers a patch of the receiver that is texel_world_size wide.
// On a surface that is tilted relative to the light, the depth across that patch changes by up to
// texel_world_size * tan(angle between normal and light). Half the receiver pixels in the patch end up slightly
// *behind* the stored depth, so the surface shadows itself in a striped/moire pattern: acne.
//
// Two complementary fixes, both scaled to the actual error instead of a magic constant:
// 1. Slope-scaled depth bias on the shadow rasterizer (Renderer::update_shadow_rasterizer_state). The hardware pushes
//    each caster's depth back by SlopeScaledDepthBias * (depth change per shadow texel), so steep surfaces get more
//    bias and surfaces facing the light get almost none.
// 2. Normal offset (below). The receiver position is moved along its geometric normal by a few shadow texels before
//    it is projected into the light. That moves the lookup out of the surface's own texels, and since it is measured
//    in texels of the cascade being sampled it stays correct for every cascade.
//
// Both grow with the slope, so a surface facing the light gets (almost) no bias and contact shadows stay attached.
// Too much of either detaches shadows from their casters (peter-panning); DepthBiasClamp caps the slope term.
float4 compute_shadow(float4 world_pos, float4 view_pos, in DirectionalLightInfo info, float3 geometric_normal)
{
	if (info.num_cascades <= 0)
	{
		return 0.0;
	}

	float w, h, elements;
	g_shadow_map.GetDimensions(w, h, elements);
	float2 shadow_texel_size = float2(rcp(w), rcp(h));

	float depth = view_pos.z;

	uint layer = compute_shadow_cascade(depth, info);
#ifdef DEBUG_SHADOW
	float4 debugColor = get_cascade_debug_color(layer);
	return debugColor;
#endif

	float3 light = -normalize(info.direction.xyz);
	float3 n = normalize(geometric_normal);
	float n_dot_l = saturate(dot(n, light));

	// Normal offset: N texels of *this* cascade, more at grazing angles and none when facing the light
	// (cascade_distance[layer].y holds the world-space size of one shadow texel, see Renderer::draw_world).
	float texel_world_size = info.cascade_distance[layer].y;
	float normal_offset = info.shadow_normal_offset * texel_world_size * (1.0 - n_dot_l);
	float4 offset_world_pos = float4(world_pos.xyz + n * normal_offset, 1.0);

	float4 light_space_pos = mul(info.cascade[layer], offset_world_pos);
	
	// Calculate our sampling coordinates relative to our light projection
	// taken from https://learnopengl.com/Advanced-Lighting/Shadows/Shadow-Mapping
	float3 proj_coords = map_projected_to_uv(light_space_pos.xyz / light_space_pos.w);
	float current_depth = proj_coords.z;
	if (current_depth > 1.0 || current_depth < 0.0)
	{
		return 0.0;
	}

	// 3x3 PCF. No extra bias in here: the depth bias was applied when the shadow map was rendered.
	float4 shadow = 0.0;
	for(int x = -1; x <= 1; ++x)
	{
		for(int y = -1; y <= 1; ++y)
		{
			float closest_depth = g_shadow_map.SampleLevel(g_SamplerPointClamp, float3(proj_coords.xy + float2(x,y)*shadow_texel_size, layer), 0).r;
			shadow += (current_depth > closest_depth ? 1.0 : 0.0);
		}
	}
	shadow /= 9.0;

	return shadow;
}