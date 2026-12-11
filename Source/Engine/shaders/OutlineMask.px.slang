// Selection outline mask (RenderPass::OutlineCoverage / RenderPass::OutlineVisible).
// The blend state picks the channel: red-only for coverage, green-only for the visible part.
// Takes no inputs from the vertex shader, so any material vertex shader links.
[shader("pixel")]
float4 main() : SV_Target
{
	return float4(1.0f, 1.0f, 0.0f, 0.0f);
}
