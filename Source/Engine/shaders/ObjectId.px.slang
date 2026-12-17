import CommonScene;

// Object id pass (RenderPass::ObjectId).
// Writes the per-draw object id into an R32_UINT target so the editor can read back what is under the cursor.
// Takes no inputs from the vertex shader: every pixel of a draw gets the same id, so any material vertex shader links.
[shader("pixel")]
uint main() : SV_Target
{
	return g_ObjectId;
}
