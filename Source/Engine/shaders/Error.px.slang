struct VS_OUT
{
	float4 position : SV_Position;
	float4 normal   : NORMAL0;

	float4 viewPosition : POSITION0;
	float4 worldPosition : POSITION1;
	float4 worldNormal : NORMAL1;
	float4 viewNormal : NORMAL2;
};

[shader("pixel")]
float4 main(VS_OUT vout) : SV_Target
{
	float3 final_colour = float3(0.0,1.0,1.0);
	return float4(final_colour, 1.0);
}
