#include "engine.pch.h"
#include "Debug.h"
#include "ShaderTypes.h"

namespace
{
static float4 const c_hlslpp_identity_r0 = { 1.0f, 0.0f, 0.0f, 0.0f };
static float4 const c_hlslpp_identity_r1 = { 0.0f, 1.0f, 0.0f, 0.0f };
static float4 const c_hlslpp_identity_r2 = { 0.0f, 0.0f, 1.0f, 0.0f };
static float4 const c_hlslpp_identity_r3 = { 0.0f, 0.0f, 0.0f, 1.0f };
} // namespace

namespace Graphics
{

namespace Debug
{
using namespace DirectX;

static inline void draw_cube(PrimitiveBatch<VertexPositionColor>* batch,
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

    VertexPositionColor verts[8];
    for (size_t i = 0; i < 8; ++i)
    {
        float4 v = hlslpp::mul(c_verts[i], mat_world);
        hlslpp::store(float3(v.xyz), reinterpret_cast<f32*>(&verts[i].position));
        hlslpp::store(color, reinterpret_cast<f32*>(&verts[i].color));
    }

    batch->DrawIndexed(D3D_PRIMITIVE_TOPOLOGY_LINELIST, c_indices, static_cast<UINT>(std::size(c_indices)), verts, 8);
}

void draw(PrimitiveBatch<VertexPositionColor>* batch,
    BoundingSphere const& sphere,
    float4 color)
{
    float3 center{};
    hlslpp::load(center, const_cast<f32*>(reinterpret_cast<f32 const*>(&sphere.Center)));
    float4 origin(center, 1.0f);

    f32 const radius = sphere.Radius;

    float4 xaxis = c_hlslpp_identity_r1 * radius;
    float4 yaxis = c_hlslpp_identity_r2 * radius;
    float4 zaxis = c_hlslpp_identity_r3 * radius;

    draw_ring(batch, origin, xaxis, zaxis, color);
    draw_ring(batch, origin, xaxis, yaxis, color);
    draw_ring(batch, origin, yaxis, zaxis, color);
}

void draw(PrimitiveBatch<VertexPositionColor>* batch,
    BoundingBox const& box,
    float4 color)
{
    float4x4 mat_world = float4x4::scale(box.Extents.x, box.Extents.y, box.Extents.z);

    float3 center{};
    hlslpp::load(center, const_cast<f32*>(reinterpret_cast<f32 const*>(&box.Center)));
    float4 position(center, 1.0f);
    mat_world.vec3 = position.vec;

    draw_cube(batch, mat_world, color);
}

void draw(PrimitiveBatch<VertexPositionColor>* batch,
    BoundingOrientedBox const& obb,
    float4 color)
{
    hlslpp::float4 rot;
    hlslpp::load(rot, const_cast<f32*>(reinterpret_cast<f32 const*>(&obb.Orientation)));

    auto rotation = hlslpp::quaternion(rot);
    float4x4 mat_world = float4x4(rotation);
    float4x4 mat_scale = float4x4::scale(obb.Extents.x, obb.Extents.y, obb.Extents.z);
    mat_world = hlslpp::mul(mat_scale, mat_world);

    float3 center{};
    hlslpp::load(center, const_cast<f32*>(reinterpret_cast<f32 const*>(&obb.Center)));
    float4 position(center, 1.0f);
    mat_world.vec3 = position.vec;

    draw_cube(batch, mat_world, color);
}

void draw(PrimitiveBatch<VertexPositionColor>* batch,
    BoundingFrustum const& frustum,
    float4 color)
{
    XMFLOAT3 corners[BoundingFrustum::CORNER_COUNT];
    frustum.GetCorners(corners);

    VertexPositionColor verts[24] = {};
    verts[0].position = corners[0];
    verts[1].position = corners[1];
    verts[2].position = corners[1];
    verts[3].position = corners[2];
    verts[4].position = corners[2];
    verts[5].position = corners[3];
    verts[6].position = corners[3];
    verts[7].position = corners[0];

    verts[8].position = corners[0];
    verts[9].position = corners[4];
    verts[10].position = corners[1];
    verts[11].position = corners[5];
    verts[12].position = corners[2];
    verts[13].position = corners[6];
    verts[14].position = corners[3];
    verts[15].position = corners[7];

    verts[16].position = corners[4];
    verts[17].position = corners[5];
    verts[18].position = corners[5];
    verts[19].position = corners[6];
    verts[20].position = corners[6];
    verts[21].position = corners[7];
    verts[22].position = corners[7];
    verts[23].position = corners[4];

    for (size_t j = 0; j < std::size(verts); ++j)
    {
        verts[j].color = { color.x, color.y, color.z, color.w };
    }

    batch->Draw(D3D_PRIMITIVE_TOPOLOGY_LINELIST, verts, static_cast<UINT>(std::size(verts)));
}

void draw_grid(PrimitiveBatch<VertexPositionColor>* batch,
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

        XMFLOAT4 col;
        XMFLOAT3 pos0, pos1;
        hlslpp::store(color, reinterpret_cast<f32*>(&col));
        hlslpp::store(float3((scale - y_axis).xyz), reinterpret_cast<f32*>(&pos0));
        hlslpp::store(float3((scale + y_axis).xyz), reinterpret_cast<f32*>(&pos1));

        VertexPositionColor v1(pos0, col);
        VertexPositionColor v2(pos1, col);
        batch->DrawLine(v1, v2);
    }

    for (size_t i = 0; i <= y_divs; ++i)
    {
        f32 percent = static_cast<f32>(i) / static_cast<f32>(y_divs);
        percent = (percent * 2.f) - 1.f;
        float4 scale = y_axis * percent;
        scale += origin;

        XMFLOAT4 col;
        XMFLOAT3 pos0, pos1;
        hlslpp::store(color, reinterpret_cast<f32*>(&col));
        hlslpp::store(float3((scale - x_axis).xyz), reinterpret_cast<f32*>(&pos0));
        hlslpp::store(float3((scale + x_axis).xyz), reinterpret_cast<f32*>(&pos1));

        VertexPositionColor v1(pos0, col);
        VertexPositionColor v2(pos1, col);
        batch->DrawLine(v1, v2);
    }
}

void draw_ring(PrimitiveBatch<VertexPositionColor>* batch,
    float4 const& origin,
    float4 const& major_axis,
    float4 const& minor_axis,
    float4 const& color)
{
    static constexpr size_t c_ring_segments = 32;

    VertexPositionColor verts[c_ring_segments + 1];

    f32 angle_delta = XM_2PI / static_cast<f32>(c_ring_segments);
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
        verts[i].position = { pos.x, pos.y, pos.z };
        verts[i].color = { color.x, color.y, color.z, color.w };

        // Standard formula to rotate a vector.
        float4 new_cos = incremental_cos * cos_delta - incremental_sin * sin_delta;
        float4 new_sin = incremental_cos * sin_delta + incremental_sin * cos_delta;
        incremental_cos = new_cos;
        incremental_sin = new_sin;
    }
    verts[c_ring_segments] = verts[0];

    batch->Draw(D3D_PRIMITIVE_TOPOLOGY_LINESTRIP, verts, c_ring_segments + 1);
}

void draw_ray(PrimitiveBatch<VertexPositionColor>* batch,
    float4 origin,
    float4 direction,
    bool normalize,
    float4 color)
{
    VertexPositionColor verts[3];
    hlslpp::store(float3(origin.xyz), reinterpret_cast<f32*>(&verts[0].position));

    float3 norm_direction = hlslpp::normalize(direction.xyz);
    float3 ray_direction = normalize ? norm_direction : direction.xyz;

    float3 perp_vector = hlslpp::cross(norm_direction.xyz, float3(0.0f, 1.0f, 0.0f));

    if (hlslpp::length(perp_vector) == float1(0.0f))
    {
        perp_vector = hlslpp::cross(norm_direction.xyz, float3(0.0f, 0.0f, 1.0f));
    }
    perp_vector = hlslpp::normalize(perp_vector);

    hlslpp::store(ray_direction + origin.xyz, reinterpret_cast<f32*>(&verts[1].position));
    perp_vector = perp_vector * 0.0625f;
    norm_direction = norm_direction * -0.25f;
    ray_direction = perp_vector + ray_direction;
    ray_direction = norm_direction + ray_direction;
    hlslpp::store(ray_direction + origin.xyz, reinterpret_cast<f32*>(&verts[2].position));

    hlslpp::store(color, reinterpret_cast<f32*>(&verts[0].color));
    hlslpp::store(color, reinterpret_cast<f32*>(&verts[1].color));
    hlslpp::store(color, reinterpret_cast<f32*>(&verts[2].color));

    batch->Draw(D3D_PRIMITIVE_TOPOLOGY_LINESTRIP, verts, 2);
}

void draw_triangle(PrimitiveBatch<VertexPositionColor>* batch,
    FXMVECTOR point_a,
    FXMVECTOR point_b,
    FXMVECTOR point_c,
    GXMVECTOR color)
{
    VertexPositionColor verts[4];
    XMStoreFloat3(&verts[0].position, point_a);
    XMStoreFloat3(&verts[1].position, point_b);
    XMStoreFloat3(&verts[2].position, point_c);
    XMStoreFloat3(&verts[3].position, point_a);

    XMStoreFloat4(&verts[0].color, color);
    XMStoreFloat4(&verts[1].color, color);
    XMStoreFloat4(&verts[2].color, color);
    XMStoreFloat4(&verts[3].color, color);

    batch->Draw(D3D_PRIMITIVE_TOPOLOGY_LINESTRIP, verts, 4);
}

void draw_quad(PrimitiveBatch<VertexPositionColor>* batch,
    float4 point_a,
    float4 point_b,
    float4 point_c,
    float4 point_d,
    float4 color)
{
    VertexPositionColor verts[5];
    hlslpp::store(float3(point_a.xyz), reinterpret_cast<f32*>(&verts[0].position));
    hlslpp::store(float3(point_b.xyz), reinterpret_cast<f32*>(&verts[1].position));
    hlslpp::store(float3(point_c.xyz), reinterpret_cast<f32*>(&verts[2].position));
    hlslpp::store(float3(point_d.xyz), reinterpret_cast<f32*>(&verts[3].position));
    hlslpp::store(float3(point_a.xyz), reinterpret_cast<f32*>(&verts[4].position));

    hlslpp::store(color, reinterpret_cast<f32*>(&verts[0].color));
    hlslpp::store(color, reinterpret_cast<f32*>(&verts[1].color));
    hlslpp::store(color, reinterpret_cast<f32*>(&verts[2].color));
    hlslpp::store(color, reinterpret_cast<f32*>(&verts[3].color));
    hlslpp::store(color, reinterpret_cast<f32*>(&verts[4].color));

    batch->Draw(D3D_PRIMITIVE_TOPOLOGY_LINESTRIP, verts, 5);
}

void draw_frustum(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch, FrustumCorners const& frustum, float4 color)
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
