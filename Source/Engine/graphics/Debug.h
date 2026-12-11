#pragma once

#include "ShaderTypes.h"
#include "PipelineCache.h"

namespace Graphics
{

struct RenderContext;
class Shader;

using FrustumCorners = std::array<float4, 8>;

namespace Debug
{

// Vertex for debug lines. Same layout as the DirectXTK VertexPositionColor it replaces: float3 position, float4 color.
struct LineVertex
{
    f32 position[3];
    f32 color[4];
};

enum class PrimitiveTopology
{
    LineList,
    LineStrip
};

// Batches 3D debug lines and flushes them as a single LineList draw into the active render pass.
class LineBatch final
{
public:
    void begin();
    void end() {}

    void draw(PrimitiveTopology topology, LineVertex const* verts, size_t count);
    void draw_line(LineVertex const& a, LineVertex const& b);

    void flush(RenderContext& ctx, float4x4 const& view_proj, TargetFormats const& targets, bool depth_test = true);
    void release(class FrameResources& frame);

private:
    std::vector<LineVertex> m_vertices;
    std::shared_ptr<Shader> m_vs;
    std::shared_ptr<Shader> m_ps;
    gfx::PipelineHandle m_pipeline;
    TargetFormats m_pipeline_targets{};
    bool m_pipeline_depth_test = true;

    std::array<gfx::BufferHandle, g_maxFramesInFlight> m_vertex_buffers{};
    std::array<u64, g_maxFramesInFlight> m_vertex_capacities{};
};

// Bounds used by the debug draws. Same fields as the DirectXCollision types they replace.
struct BoundingSphere
{
    float3 center{};
    f32 radius = 0.0f;
};

struct BoundingBox
{
    float3 center{};
    float3 extents{};
};

struct BoundingOrientedBox
{
    float3 center{};
    float3 extents{};
    float4 orientation{ 0.0f, 0.0f, 0.0f, 1.0f }; // Quaternion (x, y, z, w)
};

struct BoundingFrustum
{
    std::array<float3, 8> corners{};
};

void draw(LineBatch* batch,
    BoundingSphere const& sphere,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw(LineBatch* batch,
    BoundingBox const& box,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw(LineBatch* batch,
    BoundingOrientedBox const& obb,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw(LineBatch* batch,
    BoundingFrustum const& frustum,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_grid(LineBatch* batch,
    float4 x_axis, float4 y_axis,
    float4 origin, size_t x_divs, size_t y_divs,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_ring(LineBatch* batch,
    float4 const& origin, float4 const& major_axis, float4 const& minor_axis,
    float4 const& color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_ray(LineBatch* batch,
    float4 origin, float4 direction, bool normalize = true,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_triangle(LineBatch* batch,
    float4 point_a, float4 point_b, float4 point_c,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_quad(LineBatch* batch,
    float4 point_a, float4 point_b,
    float4 point_c, float4 point_d,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_frustum(LineBatch* batch, FrustumCorners const& corners, float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

} // namespace Debug

} // namespace Graphics
