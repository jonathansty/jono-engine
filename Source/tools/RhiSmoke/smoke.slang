// RhiSmoke: one triangle generated from SV_VertexID, tinted by a constant buffer pushed to set 0, binding 0.

struct SmokeParams
{
    float4 tint;
};

[[vk::binding(0, 0)]]
ConstantBuffer<SmokeParams> g_params;

struct VsOut
{
    float4 position : SV_Position;
    float3 color : COLOR0;
};

[shader("vertex")]
VsOut vs_main(uint vertex_id : SV_VertexID)
{
    static const float2 c_positions[3] = { float2(0.0, -0.6), float2(0.6, 0.6), float2(-0.6, 0.6) };
    static const float3 c_colors[3] = { float3(1.0, 0.2, 0.2), float3(0.2, 1.0, 0.2), float3(0.2, 0.4, 1.0) };

    VsOut output;
    output.position = float4(c_positions[vertex_id], 0.0, 1.0);
    output.color = c_colors[vertex_id];
    return output;
}

[shader("fragment")]
float4 ps_main(VsOut input) : SV_Target
{
    return float4(input.color * g_params.tint.rgb, 1.0);
}
