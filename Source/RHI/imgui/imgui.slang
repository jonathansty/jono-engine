// Dear ImGui draw shader. Draws the ImGui vertex/index lists onto the swapchain.
// C++ side: imgui_renderer.cpp (ImGuiPushConstants, vertex layout of ImDrawVert).
// Set 0 is a push descriptor set, written per draw command.

// Matches ImDrawVert: pos (2 floats), uv (2 floats), col (4 bytes, read as R8G8B8A8Unorm).
struct VSInput {
    float2 Pos;
    float2 UV;
    float4 Color;
};

struct VSOutput {
    float4 Pos : SV_POSITION;
    float2 UV;
    float4 Color;
};

// Maps ImGui pixel coordinates to clip space: clip = pos * scale + translate.
// Both are y-down, so no flip is needed.
struct ImGuiPushConstants
{
    float2 scale;
    float2 translate;
};
[[vk::push_constant]] ImGuiPushConstants g_Transform;

[[vk::binding(0, 0)]]
Sampler2D<float4> g_Texture;

// ImGui colours are authored in sRGB. The swapchain is *_Srgb, so the hardware encodes our output
// linear -> sRGB on write. Writing the sRGB colour as-is would encode it twice and look washed out,
// so decode it to linear here first. Alpha is not sRGB encoded and stays as-is.
float3 srgb_to_linear(float3 c)
{
    float3 low = c / 12.92;
    float3 high = pow((c + 0.055) / 1.055, 2.4);
    return select(c <= 0.04045, low, high);
}

[shader("vertex")]
VSOutput mainVS(VSInput input)
{
    VSOutput output;
    output.Pos = float4(input.Pos * g_Transform.scale + g_Transform.translate, 0.0, 1.0);
    output.UV = input.UV;
    output.Color = float4(srgb_to_linear(input.Color.rgb), input.Color.a);
    return output;
}

[shader("fragment")]
float4 mainPS(VSOutput input) : SV_Target
{
    return input.Color * g_Texture.Sample(input.UV);
}
