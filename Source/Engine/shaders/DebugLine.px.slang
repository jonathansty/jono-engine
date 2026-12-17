struct PS_IN
{
    float4 position : SV_Position;
    float4 color    : COLOR0;
};

[shader("fragment")]
float4 main(PS_IN pin) : SV_Target
{
    return pin.color;
}
