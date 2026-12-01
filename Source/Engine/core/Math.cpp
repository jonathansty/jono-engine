#include "engine.pch.h"
#include "Math.h"

namespace Math
{

float3 compute_normal(float3 p0, float3 p1, float3 p2)
{
    float3 u = p1 - p0;
    float3 v = p2 - p0;

    float3 normal = cross(u, v);
    return hlslpp::normalize(normal);
}

float4x4 compute_inverse_transpose(float4x4 matrix)
{
    float4x4 result = matrix;
    result.f32_128_3[0] = 0.0f;
    result.f32_128_3[1] = 0.0f;
    result.f32_128_3[2] = 0.0f;
    result.f32_128_3[3] = 1.0f;

    return transpose(inverse(result));
}

void transform_frustum(FrustumCorners& corners, float4x4 matrix)
{
    for (u32 i = 0; i < corners.size(); ++i)
    {
        corners[i] = hlslpp::mul(corners[i], matrix);
    }
}

bool test_frustum_sphere(Frustum const& frustum, float3 pos, f32 radius)
{
    bool inside = true;
    for (std::size_t i = 0; i < frustum.m_planes.size(); ++i)
    {
        float3 normal = frustum.m_planes[i].normal;
        float3 to_plane_center = pos - frustum.m_planes[i].p[0].xyz;

        // Distance to plane
        f32 d = hlslpp::dot(to_plane_center, normal);
        if (d > radius)
        {
            inside = false;
            break;
        }
    }

    return inside;
}

Frustum Frustum::from_fov(f32 n, f32 f, f32 fov, f32 vertical_fov)
{
    Frustum result{};

    f32 tan_half_fov = std::tan(fov / 2.0f);
    f32 tan_half_vfov = std::tan(vertical_fov / 2.0f);

    f32 x1 = n * tan_half_fov;
    f32 x2 = f * tan_half_fov;
    f32 y1 = n * tan_half_vfov;
    f32 y2 = f * tan_half_vfov;

    // Calculate the frustum in view space
    result.m_corners[0] = { x1, y1, n, 1.0f }; // Front top right
    result.m_corners[1] = { -x1, y1, n, 1.0f }; // Front top left
    result.m_corners[2] = { x1, -y1, n, 1.0f }; // Front bottom right
    result.m_corners[3] = { -x1, -y1, n, 1.0f }; // Front bottom left
    result.m_corners[4] = { x2, y2, f, 1.0f }; // Back top right
    result.m_corners[5] = { -x2, y2, f, 1.0f }; // Back top left
    result.m_corners[6] = { x2, -y2, f, 1.0f }; // Back bottom right
    result.m_corners[7] = { -x2, -y2, f, 1.0f }; // Back bottom left

    // Front
    result.calculate_planes();

    return result;
}

Frustum Frustum::from_vp(float4x4 const& vp)
{
    Frustum result{};

    f32 n = 0.0f;
    f32 f = 1.0f;

    // Calculate the frustum in view space
    result.m_corners[0] = { 1.0f, 1.0f, n, 1.0f };
    result.m_corners[1] = { -1.0f, 1.0f, n, 1.0f };
    result.m_corners[2] = { 1.0f, -1.0f, n, 1.0f };
    result.m_corners[3] = { -1.0f, -1.0f, n, 1.0f };
    result.m_corners[4] = { 1.0f, 1.0f, f, 1.0f };
    result.m_corners[5] = { -1.0f, 1.0f, f, 1.0f };
    result.m_corners[6] = { 1.0f, -1.0f, f, 1.0f };
    result.m_corners[7] = { -1.0f, -1.0f, f, 1.0f };

    float4x4 inv_m = hlslpp::inverse(vp);
    transform_frustum(result.m_corners, inv_m);
    for (u32 i = 0; i < 8; ++i)
    {
        // Perspective divide
        result.m_corners[i].xyz = result.m_corners[i].xyz / result.m_corners[i].w;
        result.m_corners[i].w = 1.0f;
    }

    result.calculate_planes();
    return result;
}

void Frustum::transform(float4x4 const& mat)
{
    for (u32 i = 0; i < m_corners.size(); ++i)
    {
        m_corners[i] = hlslpp::mul(m_corners[i], mat);
    }
    calculate_planes();
}

void Frustum::calculate_planes()
{
    m_planes[static_cast<std::size_t>(FrustumPlaneId::Front)] = FrustumPlane(m_corners[1], m_corners[0], m_corners[2], m_corners[3]);
    m_planes[static_cast<std::size_t>(FrustumPlaneId::Back)] = FrustumPlane(m_corners[4], m_corners[5], m_corners[7], m_corners[6]);

    m_planes[static_cast<std::size_t>(FrustumPlaneId::Left)] = FrustumPlane(m_corners[5], m_corners[1], m_corners[3], m_corners[7]);
    m_planes[static_cast<std::size_t>(FrustumPlaneId::Right)] = FrustumPlane(m_corners[0], m_corners[4], m_corners[6], m_corners[2]);

    m_planes[static_cast<std::size_t>(FrustumPlaneId::Top)] = FrustumPlane(m_corners[1], m_corners[5], m_corners[4], m_corners[0]);
    m_planes[static_cast<std::size_t>(FrustumPlaneId::Bottom)] = FrustumPlane(m_corners[7], m_corners[3], m_corners[2], m_corners[6]);
}

// Plane passed in as follows:
//  a ---- b
//  |      |
//  d ---- c
FrustumPlane::FrustumPlane(float4 a, float4 b, float4 c, float4 d)
{
    p[0] = a;
    p[1] = b;
    p[2] = c;
    p[3] = d;

    float3 a_vec = hlslpp::normalize(b - a).xyz;
    float3 b_vec = hlslpp::normalize(d - a).xyz;
    normal = hlslpp::normalize(hlslpp::cross(a_vec, b_vec));

    center = (a + b + c + d) / 4.0f;
}

} // namespace Math

namespace hlslpp_helpers
{
float3 to_euler(hlslpp::quaternion q)
{
    // https://en.wikipedia.org/wiki/Conversion_between_quaternions_and_Euler_angles
    float3 angles;

    // roll (x-axis rotation)
    float1 sinr_cosp = 2 * (q.w * q.x + q.y * q.z);
    float1 cosr_cosp = 1 - 2 * (q.x * q.x + q.y * q.y);
    angles.x = hlslpp::atan2(sinr_cosp, cosr_cosp);

    // pitch (y-axis rotation)
    float1 sinp = 2 * (q.w * q.y - q.z * q.x);
    if (hlslpp::all(hlslpp::abs(sinp) >= float1(1)))
        angles.y = std::copysign(3.1415f / 2, float(sinp)); // use 90 degrees if out of range
    else
        angles.y = hlslpp::asin(sinp);

    // yaw (z-axis rotation)
    float1 siny_cosp = 2 * (q.w * q.z + q.x * q.y);
    float1 cosy_cosp = 1 - 2 * (q.y * q.y + q.z * q.z);
    angles.z = hlslpp::atan2(siny_cosp, cosy_cosp);

    return angles;
}

} // namespace hlslpp_helpers
