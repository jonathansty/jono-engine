#pragma once

// Vulkan bakes rasterizer state, depth state, blend state, vertex input, shaders, the render target formats and the
// sample count into one pipeline object. The engine keeps presets for each piece and builds pipelines lazily from a
// key:
//
//     PipelineKey key{ .vs = mat->vs(), .ps = mat->ps(), .vertex_layout = vs->get_usage_flags(),
//                      .raster = RasterPreset::CullBack, .depth = DepthPreset::Equal, .blend = BlendPreset::Default,
//                      .targets = m_opaque_targets };
//     gfx::PipelineHandle pso = m_pipelines.get(key);   // created on first use, cached after
//
// Graphics thread only: pipelines are created while recording. The first use of a new combination costs a
// vkCreateGraphicsPipelines (tens of ms, see RhiSmoke log); acceptable for now, a warm-up/prewarm pass is a follow-up.

#include "gfx/rhi.h"
#include "gfx/shader_cache.h"

#include "VertexLayout.h"

#include <unordered_map>

namespace Graphics
{

// Which pass uses which preset is decided in Renderer.cpp / Material.

// Rasterizer presets. Front face is Clockwise everywhere; this works because the viewport has a negative height
// (clip space y-up).
// The shadow pass's own rasterizer states (Renderer::m_shadow_rs*, cull mode + bias from ShadowBiasSettings) are
// CullBack/CullFront/CullNone plus PipelineKey::depth_bias_*.
enum class RasterPreset : u8
{
    CullNone,
    CullFront,
    CullBack,
};

// Depth presets (depth write on unless noted). Reverse-Z is the caller's choice of GreaterEqual vs LessEqual.
enum class DepthPreset : u8
{
    GreaterEqual,      // test >=, write
    Equal,             // test ==, write
    LessEqual,         // test <=, write
    NoDepth,           // no test, no write
    LessEqualReadOnly, // test <=, no write
};

// Graphics.cpp BlendState. Maps onto gfx::BlendPreset + PipelineKey::color_write_mask:
//   Default              -> Opaque, mask RGBA
//   AlphaBlend           -> Alpha (colour: src_alpha / inv_src_alpha; alpha: ONE / ZERO), mask RGBA
//   WriteRed / WriteGreen-> Opaque, mask R / G (outline mask)
//   AlphaBlendColourOnly -> Alpha, mask RGB
// If gfx::BlendPreset::Alpha's alpha-channel factors differ from ONE/ZERO, add a preset to the RHI (gfx_flags.h)
// rather than accepting a different result.
enum class BlendPreset : u8
{
    Default,
    AlphaBlend,
    WriteRed,
    WriteGreen,
    AlphaBlendColourOnly,
};

// Formats and sample count of the pass the pipeline draws into. Each pass owns one of these (RenderTargets.h).
struct TargetFormats
{
    std::array<gfx::ColorFormat, 4> colors{ gfx::ColorFormat::Undefined, gfx::ColorFormat::Undefined, gfx::ColorFormat::Undefined, gfx::ColorFormat::Undefined };
    u8 color_count = 0;
    gfx::ColorFormat depth = gfx::ColorFormat::Undefined;
    u8 sample_count = 1;

    bool operator==(TargetFormats const&) const = default;
};

struct PipelineKey
{
    // Shaders from the RHI ShaderCache. Compute pipelines set only `cs`.
    gfx::ShaderHandle vs;
    gfx::ShaderHandle ps;
    gfx::ShaderHandle cs;

    // The mesh's vertex layout; the pipeline reads only the attributes the vertex shader declares (reflected
    // locations), so meshes with extra attributes share a pipeline per layout.
    VertexLayoutFlags vertex_layout{};

    RasterPreset raster = RasterPreset::CullBack;
    DepthPreset depth = DepthPreset::GreaterEqual;
    BlendPreset blend = BlendPreset::Default;
    gfx::PrimitiveTopology topology = gfx::PrimitiveTopology::TriangleList;

    // Shadow pass only (from ShadowBiasSettings); all zero means no depth bias.
    f32 depth_bias_constant = 0.0f;
    f32 depth_bias_slope = 0.0f;
    f32 depth_bias_clamp = 0.0f;

    TargetFormats targets;

    bool operator==(PipelineKey const&) const = default;
};

struct PipelineKeyHash
{
    size_t operator()(PipelineKey const& key) const;
};

class PipelineCache final
{
public:
    // Creates the pipeline on first use. Always use_push_descriptors = true. Returns a handle even when the shader
    // failed to compile (IRHIPipeline::is_valid() == false); command buffers skip draws with invalid pipelines, so a
    // broken shader shows nothing instead of crashing, and a hot reload fixes it in place.
    gfx::PipelineHandle get(PipelineKey const& key);

    // Fills a PipelineDesc from the presets. Exposed for one-off pipelines that aren't cached.
    static void apply_presets(PipelineKey const& key, gfx::PipelineDesc& desc);

    // Hands every pipeline to FrameResources::defer_release. Window resize changes nothing here; an MSAA mode change
    // does (TargetFormats::sample_count is in the key, so old entries just stop being used; clear() frees them).
    // Shader hot reload: the RHI rebuilds pipelines in place (recreate_pipeline), handles stay valid.
    void clear(class FrameResources& frame);

private:
    std::unordered_map<PipelineKey, gfx::PipelineHandle, PipelineKeyHash> m_pipelines;
};

} // namespace Graphics
