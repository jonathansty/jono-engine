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

float4 compute_shadow(float4 world_pos, float4 view_pos, in DirectionalLightInfo info, float3 normal) 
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
	float4 light_space_pos = mul(info.cascade[layer], world_pos);
	
	// Calculate our sampling coordinates relative to our light projection
	// taken from https://learnopengl.com/Advanced-Lighting/Shadows/Shadow-Mapping
	float3 proj_coords = map_projected_to_uv(light_space_pos.xyz / light_space_pos.w);
	float current_depth = proj_coords.z;
	if (current_depth > 1.0 || current_depth < 0.0)
	{
		return 0.0;
	}

	float bias = max(0.0005 * (1.0 - saturate(dot(normal, light))), 0.00005);

	// Samples the depth from the depth texture
	float4 shadow = 0.0;
	for(int x = -1; x <= 1; ++x)
	{
		for(int y = -1; y <= 1; ++y)
		{
			float closest_depth = g_shadow_map.SampleLevel(g_SamplerPointClamp, float3(proj_coords.xy + float2(x,y)*shadow_texel_size, layer), 0).r;
			shadow += ( (current_depth - bias) > closest_depth ? 1.0 : 0.0);
		}
	}
	shadow /= 9.0;

	return shadow;
}