#include "graphics.pch.h"
#include "PipelineCache.h"

#include "FrameResources.h"

namespace Graphics
{

namespace
{

// Raster presets: only the cull mode varies. The front face is Clockwise, depth bias is 0 and depth clip is on.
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

// Depth presets: depth test enabled, depth write on, stencil off, with only the compare function changing.
// Depth writes are off whenever the depth test is off, so NoDepth turns both off.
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
// (every colour target uses the same blend state and mask).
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
        // Alpha: colour src_alpha / inv_src_alpha, alpha ONE / ZERO (the RHI's Alpha preset).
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

// Parity with the model vertex streams in Source/Engine/core/ModelResource.h (kept decoupled from Engine headers).
// Binding N == ModelVertexStreamType N, so the renderer binds the streams in that order starting at binding 0.
//
// Binding 0, ModelVertexPosition (stride 12):
//   position (float3)      @ 0
// Binding 1, ModelVertexAttributes (stride 156):
//   normal (float3)        @ 0
//   tangent[0..3] (float3) @ 12, 24, 36, 48
//   color[0..3] (float4)   @ 60, 76, 92, 108
//   uv[0..3] (float2)      @ 124, 132, 140, 148
constexpr u32 c_model_position_binding = 0;
constexpr u32 c_model_position_stride = 12;
constexpr u32 c_model_position_offset = 0;

constexpr u32 c_model_attribute_binding = 1;
constexpr u32 c_model_attribute_stride = 156;
constexpr u32 c_model_normal_offset = 0;
constexpr u32 c_model_tangent_offset = 12;
constexpr u32 c_model_tangent_stride = 12;
constexpr u32 c_model_colour_offset = 60;
constexpr u32 c_model_colour_stride = 16;
constexpr u32 c_model_uv_offset = 124;
constexpr u32 c_model_uv_stride = 8;

constexpr u32 c_model_binding_count = 2;
constexpr std::array<u32, c_model_binding_count> c_model_binding_strides{ c_model_position_stride, c_model_attribute_stride };

struct VertexAttributeMapping
{
    VertexLayoutFlags flag;
    u32 location;
    gfx::VertexFormat format;
    u32 binding;
    u32 offset;
};

constexpr u32 c_attr = c_model_attribute_binding;
constexpr std::array<VertexAttributeMapping, 14> c_vertex_attribute_mappings{ {
    { VertexLayoutFlags::Position, 0, gfx::VertexFormat::Float3, c_model_position_binding, c_model_position_offset },
    { VertexLayoutFlags::Normal, 1, gfx::VertexFormat::Float3, c_attr, c_model_normal_offset },
    { VertexLayoutFlags::Tangent0, 2, gfx::VertexFormat::Float3, c_attr, c_model_tangent_offset + 0 * c_model_tangent_stride },
    { VertexLayoutFlags::Tangent1, 3, gfx::VertexFormat::Float3, c_attr, c_model_tangent_offset + 1 * c_model_tangent_stride },
    { VertexLayoutFlags::Tangent2, 4, gfx::VertexFormat::Float3, c_attr, c_model_tangent_offset + 2 * c_model_tangent_stride },
    { VertexLayoutFlags::Tangent3, 5, gfx::VertexFormat::Float3, c_attr, c_model_tangent_offset + 3 * c_model_tangent_stride },
    { VertexLayoutFlags::UV0, 6, gfx::VertexFormat::Float2, c_attr, c_model_uv_offset + 0 * c_model_uv_stride },
    { VertexLayoutFlags::UV1, 7, gfx::VertexFormat::Float2, c_attr, c_model_uv_offset + 1 * c_model_uv_stride },
    { VertexLayoutFlags::UV2, 8, gfx::VertexFormat::Float2, c_attr, c_model_uv_offset + 2 * c_model_uv_stride },
    { VertexLayoutFlags::UV3, 9, gfx::VertexFormat::Float2, c_attr, c_model_uv_offset + 3 * c_model_uv_stride },
    { VertexLayoutFlags::Colour0, 10, gfx::VertexFormat::Float4, c_attr, c_model_colour_offset + 0 * c_model_colour_stride },
    { VertexLayoutFlags::Colour1, 11, gfx::VertexFormat::Float4, c_attr, c_model_colour_offset + 1 * c_model_colour_stride },
    { VertexLayoutFlags::Colour2, 12, gfx::VertexFormat::Float4, c_attr, c_model_colour_offset + 2 * c_model_colour_stride },
    { VertexLayoutFlags::Colour3, 13, gfx::VertexFormat::Float4, c_attr, c_model_colour_offset + 3 * c_model_colour_stride },
} };

// Only bindings that at least one attribute reads are declared, so a Position-only (depth) layout needs just the
// position buffer bound at binding 0.
void apply_vertex_layout(VertexLayoutFlags layout, gfx::PipelineDesc& desc)
{
    desc.vertex_layout.attributes.clear();
    desc.vertex_bindings.clear();

    if (layout == VertexLayoutFlags{})
    {
        desc.use_vertex_inputs = false;
        desc.vertex_layout.stride = 0;
        return;
    }

    desc.use_vertex_inputs = true;
    desc.vertex_layout.stride = 0; // unused: per-binding strides come from vertex_bindings

    std::array<bool, c_model_binding_count> binding_used{};
    for (VertexAttributeMapping const& entry : c_vertex_attribute_mappings)
    {
        if (any(layout & entry.flag))
        {
            desc.vertex_layout.attributes.push_back(gfx::VertexAttribute{
                .location = entry.location,
                .format = entry.format,
                .offset = entry.offset,
                .binding = entry.binding,
            });
            binding_used[entry.binding] = true;
        }
    }

    for (u32 binding = 0; binding < c_model_binding_count; ++binding)
    {
        if (binding_used[binding])
        {
            desc.vertex_bindings.push_back(gfx::VertexBinding{
                .binding = binding,
                .stride = c_model_binding_strides[binding],
                .input_rate = gfx::VertexInputRate::Vertex,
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

    // Constant bias, slope-scaled bias and bias clamp.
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
