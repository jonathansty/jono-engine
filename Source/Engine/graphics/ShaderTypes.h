#pragma once

#include "core/Types.h"
#include <DirectXMath.h>
#include <d3d11.h>

// Shaders namespace contains utility functions to convert from and to predictable memory layouts for shaders
namespace Shaders
{
struct float2
{
    float2() = default;

    constexpr float2(f32 x, f32 y)
      : x(x), y(y) {}

    float2(hlslpp::float2 const& pos)
      : x(pos.x)
      , y(pos.y)
    {
    }

    operator hlslpp::float2() const
    {
        return hlslpp::float2(x, y);
    }

    f32 x;
    f32 y;
};

struct float3
{
    float3() = default;

    float3(hlslpp::float3 const& pos)
      : x(pos.x)
      , y(pos.y)
      , z(pos.z)
    {
    }

    operator DirectX::XMFLOAT3() const
    {
        return { x, y, z };
    }

    operator hlslpp::float3() const
    {
        return hlslpp::float3(x, y, z);
    }

    f32 x;
    f32 y;
    f32 z;
};

struct float4
{
    float4() = default;

    float4(f32 x, f32 y, f32 z, f32 w)
      : x(x)
      , y(y)
      , z(z)
      , w(w)
    {
    }

    float4(hlslpp::float4 const& pos)
      : x(pos.x)
      , y(pos.y)
      , z(pos.z)
      , w(pos.w)
    {
    }

    operator hlslpp::float4() const
    {
        return hlslpp::float4(x, y, z, w);
    }

    f32 x;
    f32 y;
    f32 z;
    f32 w;
};

struct float4x4
{
    float4x4() = default;

    float4x4(hlslpp::float4x4 const& mat)
    {
        hlslpp::store(mat, data);
    }

    operator hlslpp::float4x4() const
    {
        hlslpp::float4x4 result;
        hlslpp::load(result, const_cast<f32*>(data));
        return result;
    }

    operator DirectX::XMMATRIX() const
    {
        return DirectX::XMLoadFloat4x4(reinterpret_cast<DirectX::XMFLOAT4X4 const*>(data));
    }

    f32 data[16];
};

} // namespace Shaders
