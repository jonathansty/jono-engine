struct VS_IN
{
    [[vk::location(0)]] float3 position : POSITION0;
    [[vk::location(1)]] float4 color    : COLOR0;
};

struct VS_OUT
{
    float4 position : SV_Position;
    float4 color    : COLOR0;
};

[[vk::binding(0, 0)]]
cbuffer DebugLineCB
{
    float4x4 g_ViewProj;
};

[shader("vertex")]
VS_OUT main(VS_IN vin)
{
    VS_OUT vout;
    vout.position = mul(g_ViewProj, float4(vin.position, 1.0f));
    vout.color = vin.color;
    return vout;
}
