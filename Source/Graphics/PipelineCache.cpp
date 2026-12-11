#include "graphics.pch.h"
#include "PipelineCache.h"

#include "FrameResources.h"

namespace Graphics
{

namespace
{

// Raster presets: D3D11 CD3D11_RASTERIZER_DESC defaults with CullMode overridden. FrontCounterClockwise = FALSE in the
// D3D11 default, so the front face is Clockwise. Depth bias and clip are at their D3D11 defaults (0, clip on).
void apply_raster(RasterPreset preset, gfx::PipelineDesc& desc)
{
    desc.front_face = gfx::FrontFace::Clockwise;
    switch (preset)
    {
    case RasterPreset::CullNone:
        desc.do_face_culling = false;
        desc.cull_mode = gfx::CullMode::None;
        break;
    case RasterPreset::CullFront:
        desc.do_face_culling = true;
        desc.cull_mode = gfx::CullMode::Front;
        break;
    case RasterPreset::CullBack:
        desc.do_face_culling = true;
        desc.cull_mode = gfx::CullMode::Back;
        break;
    }
}

// Depth presets: D3D11 CD3D11_DEPTH_STENCIL_DESC defaults (depth enabled, write ALL, stencil off) with DepthFunc changed.
// D3D11 drops depth writes whenever the depth test is disabled, so NoDepth turns both off.
void apply_depth(DepthPreset preset, gfx::PipelineDesc& desc)
{
    switch (preset)
    {
    case DepthPreset::GreaterEqual:
        desc.do_depth_test = true;
        desc.do_depth_write = true;
        desc.depth_compare_op = gfx::CompareOp::GreaterOrEqual;
        break;
    case DepthPreset::Equal:
        desc.do_depth_test = true;
        desc.do_depth_write = true;
        desc.depth_compare_op = gfx::CompareOp::Equal;
        break;
    case DepthPreset::LessEqual:
        desc.do_depth_test = true;
        desc.do_depth_write = true;
        desc.depth_compare_op = gfx::CompareOp::LessOrEqual;
        break;
    case DepthPreset::NoDepth:
        desc.do_depth_test = false;
        desc.do_depth_write = false;
        desc.depth_compare_op = gfx::CompareOp::Never;
        break;
    case DepthPreset::LessEqualReadOnly:
        desc.do_depth_test = true;
        desc.do_depth_write = false;
        desc.depth_compare_op = gfx::CompareOp::LessOrEqual;
        break;
    }
}

// Blend presets. The colour write mask is returned separately because it applies to every colour attachment
// (D3D11 IndependentBlendEnable = FALSE copies RenderTarget[0] to all targets).
void apply_blend(BlendPreset preset, gfx::PipelineDesc& desc, uint8_t& write_mask)
{
    write_mask = gfx::ColorWriteMask::All;
    switch (preset)
    {
    case BlendPreset::Default:
        desc.blend_preset = gfx::BlendPreset::Opaque;
        desc.do_alpha_blend = false;
        break;
    case BlendPreset::AlphaBlend:
        // Alpha: colour src_alpha / inv_src_alpha, alpha ONE / ZERO (the RHI matches the D3D11 AlphaBlend desc).
        desc.blend_preset = gfx::BlendPreset::Alpha;
        desc.do_alpha_blend = true;
        break;
    case BlendPreset::WriteRed:
        desc.blend_preset = gfx::BlendPreset::Opaque;
        desc.do_alpha_blend = false;
        write_mask = gfx::ColorWriteMask::R;
        break;
    case BlendPreset::WriteGreen:
        desc.blend_preset = gfx::BlendPreset::Opaque;
        desc.do_alpha_blend = false;
        write_mask = gfx::ColorWriteMask::G;
        break;
    case BlendPreset::AlphaBlendColourOnly:
        desc.blend_preset = gfx::BlendPreset::Alpha;
        desc.do_alpha_blend = true;
        write_mask = gfx::ColorWriteMask::R | gfx::ColorWriteMask::G | gfx::ColorWriteMask::B;
        break;
    }
}

// Parity with ModelVertex in Source/Engine/core/ModelResource.h (kept decoupled from Engine headers):
//   position (float3)      @ 0
//   normal (float3)        @ 12
//   tangent[0..3] (float3) @ 24, 36, 48, 60
//   color[0..3] (float4)   @ 72, 88, 104, 120
//   uv[0..3] (float2)      @ 136, 144, 152, 160
//   sizeof(ModelVertex) == 168
constexpr u32 c_model_vertex_stride = 168;
constexpr u32 c_model_vertex_position_offset = 0;
constexpr u32 c_model_vertex_normal_offset = 12;
constexpr u32 c_model_vertex_tangent_offset = 24;
constexpr u32 c_model_vertex_tangent_stride = 12;
constexpr u32 c_model_vertex_colour_offset = 72;
constexpr u32 c_model_vertex_colour_stride = 16;
constexpr u32 c_model_vertex_uv_offset = 136;
constexpr u32 c_model_vertex_uv_stride = 8;

struct VertexAttributeMapping
{
    VertexLayoutFlags flag;
    u32 location;
    gfx::VertexFormat format;
    u32 offset;
};

constexpr std::array<VertexAttributeMapping, 14> c_vertex_attribute_mappings{ {
    { VertexLayoutFlags::Position, 0, gfx::VertexFormat::Float3, c_model_vertex_position_offset },
    { VertexLayoutFlags::Normal, 1, gfx::VertexFormat::Float3, c_model_vertex_normal_offset },
    { VertexLayoutFlags::Tangent0, 2, gfx::VertexFormat::Float3, c_model_vertex_tangent_offset + 0 * c_model_vertex_tangent_stride },
    { VertexLayoutFlags::Tangent1, 3, gfx::VertexFormat::Float3, c_model_vertex_tangent_offset + 1 * c_model_vertex_tangent_stride },
    { VertexLayoutFlags::Tangent2, 4, gfx::VertexFormat::Float3, c_model_vertex_tangent_offset + 2 * c_model_vertex_tangent_stride },
    { VertexLayoutFlags::Tangent3, 5, gfx::VertexFormat::Float3, c_model_vertex_tangent_offset + 3 * c_model_vertex_tangent_stride },
    { VertexLayoutFlags::UV0, 6, gfx::VertexFormat::Float2, c_model_vertex_uv_offset + 0 * c_model_vertex_uv_stride },
    { VertexLayoutFlags::UV1, 7, gfx::VertexFormat::Float2, c_model_vertex_uv_offset + 1 * c_model_vertex_uv_stride },
    { VertexLayoutFlags::UV2, 8, gfx::VertexFormat::Float2, c_model_vertex_uv_offset + 2 * c_model_vertex_uv_stride },
    { VertexLayoutFlags::UV3, 9, gfx::VertexFormat::Float2, c_model_vertex_uv_offset + 3 * c_model_vertex_uv_stride },
    { VertexLayoutFlags::Colour0, 10, gfx::VertexFormat::Float4, c_model_vertex_colour_offset + 0 * c_model_vertex_colour_stride },
    { VertexLayoutFlags::Colour1, 11, gfx::VertexFormat::Float4, c_model_vertex_colour_offset + 1 * c_model_vertex_colour_stride },
    { VertexLayoutFlags::Colour2, 12, gfx::VertexFormat::Float4, c_model_vertex_colour_offset + 2 * c_model_vertex_colour_stride },
    { VertexLayoutFlags::Colour3, 13, gfx::VertexFormat::Float4, c_model_vertex_colour_offset + 3 * c_model_vertex_colour_stride },
} };

void apply_vertex_layout(VertexLayoutFlags layout, gfx::PipelineDesc& desc)
{
    desc.vertex_layout.attributes.clear();

    if (layout == VertexLayoutFlags{})
    {
        desc.use_vertex_inputs = false;
        desc.vertex_layout.stride = 0;
        return;
    }

    desc.use_vertex_inputs = true;
    desc.vertex_layout.stride = c_model_vertex_stride;

    for (VertexAttributeMapping const& entry : c_vertex_attribute_mappings)
    {
        if (any(layout & entry.flag))
        {
            desc.vertex_layout.attributes.push_back(gfx::VertexAttribute{
                .location = entry.location,
                .format = entry.format,
                .offset = entry.offset,
                .binding = 0,
            });
        }
    }
}

template <typename T>
void hash_combine(size_t& seed, T const& value)
{
    seed ^= std::hash<T>{}(value) + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
}

} // namespace

void PipelineCache::apply_presets(PipelineKey const& key, gfx::PipelineDesc& desc)
{
    if (desc.debug_name.empty())
    {
        desc.debug_name = "CachedPipeline";
    }

    desc.vs_shader = key.vs;
    desc.ps_shader = key.ps;
    desc.cs_shader = key.cs;

    desc.use_push_descriptors = true;
    desc.topology = key.topology;
    apply_vertex_layout(key.vertex_layout, desc);

    desc.attachments.color_formats.assign(key.targets.colors.begin(), key.targets.colors.begin() + key.targets.color_count);
    desc.attachments.depth_format = key.targets.depth;
    desc.sample_count = key.targets.sample_count;

    apply_raster(key.raster, desc);
    apply_depth(key.depth, desc);

    uint8_t write_mask = gfx::ColorWriteMask::All;
    apply_blend(key.blend, desc, write_mask);
    desc.color_write_masks.assign(key.targets.color_count, write_mask);

    // D3D11 DepthBias / SlopeScaledDepthBias / DepthBiasClamp map to the same three values.
    desc.depth_bias_constant = key.depth_bias_constant;
    desc.depth_bias_slope = key.depth_bias_slope;
    desc.depth_bias_clamp = key.depth_bias_clamp;
    desc.depth_bias_enable = key.depth_bias_constant != 0.0f || key.depth_bias_slope != 0.0f || key.depth_bias_clamp != 0.0f;
}

gfx::PipelineHandle PipelineCache::get(PipelineKey const& key)
{
    if (auto it = m_pipelines.find(key); it != m_pipelines.end())
        return it->second;

    gfx::PipelineDesc desc{};
    apply_presets(key, desc);

    gfx::PipelineHandle pipeline = gfx::RHI::get()->create_pipeline(desc);
    m_pipelines.emplace(key, pipeline);
    return pipeline;
}

void PipelineCache::clear(FrameResources& frame)
{
    for (auto& entry : m_pipelines)
        frame.defer_release(entry.second);
    m_pipelines.clear();
}

size_t PipelineKeyHash::operator()(PipelineKey const& key) const
{
    size_t seed = 0;
    hash_combine(seed, key.vs.index);
    hash_combine(seed, key.ps.index);
    hash_combine(seed, key.cs.index);
    hash_combine(seed, static_cast<u32>(key.vertex_layout));
    hash_combine(seed, static_cast<u32>(key.raster));
    hash_combine(seed, static_cast<u32>(key.depth));
    hash_combine(seed, static_cast<u32>(key.blend));
    hash_combine(seed, static_cast<u32>(key.topology));
    hash_combine(seed, key.depth_bias_constant);
    hash_combine(seed, key.depth_bias_slope);
    hash_combine(seed, key.depth_bias_clamp);
    for (auto const color : key.targets.colors)
        hash_combine(seed, static_cast<u32>(color));
    hash_combine(seed, key.targets.color_count);
    hash_combine(seed, static_cast<u32>(key.targets.depth));
    hash_combine(seed, key.targets.sample_count);
    return seed;
}

} // namespace Graphics
