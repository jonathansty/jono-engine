#pragma once

#include <DirectXColors.h>
#include <DirectXTK/VertexTypes.h>
#include <DirectXTK/SimpleMath.h>
#include <DirectXTK/PrimitiveBatch.h>

namespace Graphics
{

using FrustumCorners = std::array<float4, 8>;

namespace Debug
{

void draw(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    DirectX::BoundingSphere const& sphere,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    DirectX::BoundingBox const& box,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    DirectX::BoundingOrientedBox const& obb,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    DirectX::BoundingFrustum const& frustum,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_grid(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    float4 x_axis, float4 y_axis,
    float4 origin, size_t x_divs, size_t y_divs,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_ring(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    float4 const& origin, float4 const& major_axis, float4 const& minor_axis,
    float4 const& color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_ray(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    float4 origin, float4 direction, bool normalize = true,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_triangle(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    DirectX::XMVECTOR point_a, DirectX::XMVECTOR point_b, DirectX::XMVECTOR point_c,
    DirectX::GXMVECTOR color = DirectX::Colors::White);

void draw_quad(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch,
    float4 point_a, float4 point_b,
    float4 point_c, float4 point_d,
    float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

void draw_frustum(DirectX::PrimitiveBatch<DirectX::VertexPositionColor>* batch, FrustumCorners const& corners, float4 color = float4(1.0f, 1.0f, 1.0f, 1.0f));

} // namespace Debug

} // namespace Graphics
