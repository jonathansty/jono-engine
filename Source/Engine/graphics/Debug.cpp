#include "engine.pch.h"
#include "Debug.h"
#include "RenderContext.h"
#include "ShaderCache.h"
#include "ShaderTypes.h"

namespace
{
static float4 const c_hlslpp_identity_r0 = { 1.0f, 0.0f, 0.0f, 0.0f };
static float4 const c_hlslpp_identity_r1 = { 0.0f, 1.0f, 0.0f, 0.0f };
static float4 const c_hlslpp_identity_r2 = { 0.0f, 0.0f, 1.0f, 0.0f };
static float4 const c_hlslpp_identity_r3 = { 0.0f, 0.0f, 0.0f, 1.0f };

static constexpr f32 c_two_pi = 6.28318530717958647692f;
} // namespace

namespace Graphics
{

namespace Debug
{

void LineBatch::begin()
{
    m_vertices.clear();
}

void LineBatch::draw(PrimitiveTopology topology, LineVertex const* verts, size_t count)
{
    if (!verts || count == 0)
    {
        return;
    }

    if (topology == PrimitiveTopology::LineList)
    {
        size_t const pair_count = count & ~size_t(1);
        m_vertices.insert(m_vertices.end(), verts, verts + pair_count);
    }
    else if (topology == PrimitiveTopology::LineStrip && count >= 2)
    {
        m_vertices.reserve(m_vertices.size() + (count - 1) * 2);
        for (size_t i = 0; i + 1 < count; ++i)
        {
            m_vertices.push_back(verts[i]);
            m_vertices.push_back(verts[i + 1]);
        }
    }
}

void LineBatch::draw_line(LineVertex const& a, LineVertex const& b)
{
    m_vertices.push_back(a);
    m_vertices.push_back(b);
}

void LineBatch::flush(RenderContext& ctx, float4x4 const& view_proj, TargetFormats const& targets, bool depth_test)
{
    if (m_vertices.empty())
    {
        return;
    }

    if (!m_vs)
    {
        m_vs = ShaderCache::instance()->find_or_create(ShaderCreateParams::vertex_shader("Source/Engine/shaders/DebugLine.vx.slang"));
    }
    if (!m_ps)
    {
        m_ps = ShaderCache::instance()->find_or_create(ShaderCreateParams::pixel_shader("Source/Engine/shaders/DebugLine.px.slang"));
    }
    if (!m_vs || !m_ps || !m_vs->is_valid() || !m_ps->is_valid())
    {
        return;
    }

    if (!m_pipeline || !(m_pipeline_targets == targets) || m_pipeline_depth_test != depth_test)
    {
        if (m_pipeline)
        {
            ctx.frame.defer_release(std::move(m_pipeline));
        }

        PipelineKey key{};
        key.vs = m_vs->get_handle();
        key.ps = m_ps->get_handle();
        key.raster = RasterPreset::CullNone;
        key.depth = depth_test ? DepthPreset::LessEqualReadOnly : DepthPreset::NoDepth;
        key.blend = BlendPreset::AlphaBlend;
        key.topology = gfx::PrimitiveTopology::LineList;
        key.targets = targets;

        gfx::PipelineDesc desc{};
        desc.debug_name = "DebugLine";
        PipelineCache::apply_presets(key, desc);
        desc.use_push_descriptors = true;
        desc.use_vertex_inputs = true;
        desc.vertex_bindings = {
            gfx::VertexBinding{
                .binding = 0,
                .stride = sizeof(LineVertex),
                .input_rate = gfx::VertexInputRate::Vertex,
            },
        };
        desc.vertex_layout.stride = sizeof(LineVertex);
        desc.vertex_layout.attributes = {
            gfx::VertexAttribute{
                .location = 0,
                .format = gfx::VertexFormat::Float3,
                .offset = offsetof(LineVertex, position),
                .binding = 0,
            },
            gfx::VertexAttribute{
                .location = 1,
                .format = gfx::VertexFormat::Float4,
                .offset = offsetof(LineVertex, color),
                .binding = 0,
            },
        };

        m_pipeline = gfx::RHI::get()->create_pipeline(desc);
        m_pipeline_targets = targets;
        m_pipeline_depth_test = depth_test;
    }

    if (!m_pipeline || !m_pipeline->is_valid())
    {
        return;
    }

    gfx::RHI* rhi = gfx::RHI::get();
    u32 const slot = ctx.frame_slot % g_maxFramesInFlight;
    u64 const byte_size = static_cast<u64>(m_vertices.size()) * sizeof(LineVertex);

    if (!m_vertex_buffers[slot] || m_vertex_capacities[slot] < byte_size)
    {
        if (m_vertex_buffers[slot])
        {
            ctx.frame.defer_release(std::move(m_vertex_buffers[slot]));
        }

        u64 const new_capacity = std::max<u64>(byte_size + byte_size / 2, 64 * sizeof(LineVertex));
        m_vertex_buffers[slot] = rhi->create_buffer({
            .debug_name = "DebugLine VertexBuffer",
            .size = new_capacity,
            .usage_flags = gfx::BufferUsageBits::VertexBuffer,
            .allocation_flags = gfx::BufferAllocationBits::HostAccessSequentialWrite | gfx::BufferAllocationBits::CreateMapped,
        });
        m_vertex_capacities[slot] = m_vertex_buffers[slot] ? new_capacity : 0;
    }

    gfx::BufferHandle const& vb = m_vertex_buffers[slot];
    if (!vb)
    {
        return;
    }

    void* mapped = rhi->get_mapped_ptr(vb);
    if (!mapped)
    {
        return;
    }
    std::memcpy(mapped, m_vertices.data(), byte_size);
    rhi->flush_mapped_memory(vb, 0, byte_size);

    ConstantAllocation const cb = ctx.frame.push_constants(view_proj);
    ctx.cmd.bind(m_pipeline, nullptr);
    ctx.bindings.clear();
    ctx.bindings.cb(0, cb);
    ctx.bindings.flush(ctx.cmd, m_pipeline);
    ctx.cmd.bind_vertex_buffers(0, vb, uint64_t(0));
    ctx.cmd.draw(m_vertices.size(), 1, 0, 0);
}

void LineBatch::release(FrameResources& frame)
{
    if (m_pipeline)
    {
        frame.defer_release(std::move(m_pipeline));
    }
    m_vs.reset();
    m_ps.reset();
    for (u32 i = 0; i < g_maxFramesInFlight; ++i)
    {
        if (m_vertex_buffers[i])
        {
            frame.defer_release(std::move(m_vertex_buffers[i]));
        }
        m_vertex_capacities[i] = 0;
    }
}

static LineVertex make_vertex(float3 const& position, float4 const& color)
{
    LineVertex vertex{};
    hlslpp::store(position, vertex.position);
    hlslpp::store(color, vertex.color);
    return vertex;
}

static void draw_cube(LineBatch* batch,
    float4x4 mat_world,
    float4 color)
{
    static float4 const c_verts[8] = {
        float4{ -1.f, -1.f, -1.f, 1.f },
        float4{ 1.f, -1.f, -1.f, 1.f },
        float4{ 1.f, -1.f, 1.f, 1.f },
        float4{ -1.f, -1.f, 1.f, 1.f },
        float4{ -1.f, 1.f, -1.f, 1.f },
        float4{ 1.f, 1.f, -1.f, 1.f },
        float4{ 1.f, 1.f, 1.f, 1.f },
        float4{ -1.f, 1.f, 1.f, 1.f }
    };

    static u16 const c_indices[] = {
        0, 1,
        1, 2,
        2, 3,
        3, 0,
        4, 5,
        5, 6,
        6, 7,
        7, 4,
        0, 4,
        1, 5,
        2, 6,
        3, 7
    };

    LineVertex verts[8];
    for (size_t i = 0; i < 8; ++i)
    {
        float4 v = hlslpp::mul(c_verts[i], mat_world);
        verts[i] = make_vertex(float3(v.xyz), color);
    }

    // Expand the index list into a line list
    LineVertex lines[std::size(c_indices)];
    for (size_t i = 0; i < std::size(c_indices); ++i)
    {
        lines[i] = verts[c_indices[i]];
    }
    batch->draw(PrimitiveTopology::LineList, lines, std::size(lines)); // ported in M7
}

void draw(LineBatch* batch,
    BoundingSphere const& sphere,
    float4 color)
{
    float4 origin(sphere.center, 1.0f);

    f32 const radius = sphere.radius;

    float4 xaxis = c_hlslpp_identity_r1 * radius;
    float4 yaxis = c_hlslpp_identity_r2 * radius;
    float4 zaxis = c_hlslpp_identity_r3 * radius;

    draw_ring(batch, origin, xaxis, zaxis, color);
    draw_ring(batch, origin, xaxis, yaxis, color);
    draw_ring(batch, origin, yaxis, zaxis, color);
}

void draw(LineBatch* batch,
    BoundingBox const& box,
    float4 color)
{
    float4x4 mat_world = float4x4::scale(box.extents.x, box.extents.y, box.extents.z);

    float4 position(box.center, 1.0f);
    mat_world.vec3 = position.vec;

    draw_cube(batch, mat_world, color);
}

void draw(LineBatch* batch,
    BoundingOrientedBox const& obb,
    float4 color)
{
    auto rotation = hlslpp::quaternion(obb.orientation);
    float4x4 mat_world = float4x4(rotation);
    float4x4 mat_scale = float4x4::scale(obb.extents.x, obb.extents.y, obb.extents.z);
    mat_world = hlslpp::mul(mat_scale, mat_world);

    float4 position(obb.center, 1.0f);
    mat_world.vec3 = position.vec;

    draw_cube(batch, mat_world, color);
}

void draw(LineBatch* batch,
    BoundingFrustum const& frustum,
    float4 color)
{
    // Corner index pairs of the 12 frustum edges, as a line list
    static constexpr u8 c_edges[24] = {
        0, 1,
        1, 2,
        2, 3,
        3, 0,
        0, 4,
        1, 5,
        2, 6,
        3, 7,
        4, 5,
        5, 6,
        6, 7,
        7, 4
    };

    LineVertex lines[std::size(c_edges)];
    for (size_t i = 0; i < std::size(c_edges); ++i)
    {
        lines[i] = make_vertex(frustum.corners[c_edges[i]], color);
    }
    batch->draw(PrimitiveTopology::LineList, lines, std::size(lines)); // ported in M7
}

void draw_grid(LineBatch* batch,
    float4 x_axis,
    float4 y_axis,
    float4 origin,
    size_t x_divs,
    size_t y_divs,
    float4 color)
{
    x_divs = std::max<size_t>(1, x_divs);
    y_divs = std::max<size_t>(1, y_divs);

    for (size_t i = 0; i <= x_divs; ++i)
    {
        f32 percent = static_cast<f32>(i) / static_cast<f32>(x_divs);
        percent = (percent * 2.f) - 1.f;
        float4 scale = x_axis * percent;
        scale += origin;

        LineVertex v1 = make_vertex(float3((scale - y_axis).xyz), color);
        LineVertex v2 = make_vertex(float3((scale + y_axis).xyz), color);
        batch->draw_line(v1, v2); // ported in M7
    }

    for (size_t i = 0; i <= y_divs; ++i)
    {
        f32 percent = static_cast<f32>(i) / static_cast<f32>(y_divs);
        percent = (percent * 2.f) - 1.f;
        float4 scale = y_axis * percent;
        scale += origin;

        LineVertex v1 = make_vertex(float3((scale - x_axis).xyz), color);
        LineVertex v2 = make_vertex(float3((scale + x_axis).xyz), color);
        batch->draw_line(v1, v2); // ported in M7
    }
}

void draw_ring(LineBatch* batch,
    float4 const& origin,
    float4 const& major_axis,
    float4 const& minor_axis,
    float4 const& color)
{
    static constexpr size_t c_ring_segments = 32;

    LineVertex verts[c_ring_segments + 1];

    f32 angle_delta = c_two_pi / static_cast<f32>(c_ring_segments);
    // Instead of calling cos/sin for each segment we calculate
    // the sign of the angle delta and then incrementally calculate sin
    // and cosine from then on.
    float4 cos_delta = float4(cosf(angle_delta));
    float4 sin_delta = float4(sinf(angle_delta));

    float4 incremental_sin = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float4 incremental_cos = float4(1.0f, 1.0f, 1.0f, 1.0f);
    for (size_t i = 0; i < c_ring_segments; ++i)
    {
        float4 pos = hlslpp::mad(major_axis, incremental_cos, origin);
        pos = hlslpp::mad(minor_axis, incremental_sin, pos);
        verts[i] = make_vertex(float3(pos.xyz), color);

        // Standard formula to rotate a vector.
        float4 new_cos = incremental_cos * cos_delta - incremental_sin * sin_delta;
        float4 new_sin = incremental_cos * sin_delta + incremental_sin * cos_delta;
        incremental_cos = new_cos;
        incremental_sin = new_sin;
    }
    verts[c_ring_segments] = verts[0];

    batch->draw(PrimitiveTopology::LineStrip, verts, c_ring_segments + 1); // ported in M7
}

void draw_ray(LineBatch* batch,
    float4 origin,
    float4 direction,
    bool normalize,
    float4 color)
{
    LineVertex verts[3];
    verts[0] = make_vertex(float3(origin.xyz), color);

    float3 norm_direction = hlslpp::normalize(direction.xyz);
    float3 ray_direction = normalize ? norm_direction : direction.xyz;

    float3 perp_vector = hlslpp::cross(norm_direction.xyz, float3(0.0f, 1.0f, 0.0f));

    if (hlslpp::length(perp_vector) == float1(0.0f))
    {
        perp_vector = hlslpp::cross(norm_direction.xyz, float3(0.0f, 0.0f, 1.0f));
    }
    perp_vector = hlslpp::normalize(perp_vector);

    verts[1] = make_vertex(float3(ray_direction + origin.xyz), color);
    perp_vector = perp_vector * 0.0625f;
    norm_direction = norm_direction * -0.25f;
    ray_direction = perp_vector + ray_direction;
    ray_direction = norm_direction + ray_direction;
    verts[2] = make_vertex(float3(ray_direction + origin.xyz), color);

    batch->draw(PrimitiveTopology::LineStrip, verts, 3);
}

void draw_triangle(LineBatch* batch,
    float4 point_a,
    float4 point_b,
    float4 point_c,
    float4 color)
{
    LineVertex verts[4];
    verts[0] = make_vertex(float3(point_a.xyz), color);
    verts[1] = make_vertex(float3(point_b.xyz), color);
    verts[2] = make_vertex(float3(point_c.xyz), color);
    verts[3] = make_vertex(float3(point_a.xyz), color);

    batch->draw(PrimitiveTopology::LineStrip, verts, 4); // ported in M7
}

void draw_quad(LineBatch* batch,
    float4 point_a,
    float4 point_b,
    float4 point_c,
    float4 point_d,
    float4 color)
{
    LineVertex verts[5];
    verts[0] = make_vertex(float3(point_a.xyz), color);
    verts[1] = make_vertex(float3(point_b.xyz), color);
    verts[2] = make_vertex(float3(point_c.xyz), color);
    verts[3] = make_vertex(float3(point_d.xyz), color);
    verts[4] = make_vertex(float3(point_a.xyz), color);

    batch->draw(PrimitiveTopology::LineStrip, verts, 5); // ported in M7
}

void draw_frustum(LineBatch* batch, FrustumCorners const& frustum, float4 color)
{
    // Near face
    Debug::draw_quad(batch, frustum[0], frustum[1], frustum[3], frustum[2], color);

    // Left
    Debug::draw_quad(batch, frustum[1], frustum[5], frustum[7], frustum[3], color);

    // Right
    Debug::draw_quad(batch, frustum[0], frustum[4], frustum[6], frustum[2], color);

    // Top
    Debug::draw_quad(batch, frustum[0], frustum[4], frustum[5], frustum[1], color);

    // Bottom
    Debug::draw_quad(batch, frustum[2], frustum[3], frustum[7], frustum[6], color);

    // Far face
    Debug::draw_quad(batch, frustum[4], frustum[5], frustum[7], frustum[6], color);
}

} // namespace Debug
} // namespace Graphics
