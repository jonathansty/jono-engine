#pragma once

// Small math helpers for the transform gizmo. Only depends on hlslpp so the maths can be checked on its own.
//
// Conventions (hlslpp, verified):
// - Row vectors: a point transforms as mul(float4(p, 1), M), matrices compose left to right (v * A * B applies A first).
// - mul(v, q) rotates v by q (same as mul(v, float4x4(q))).
// - mul(q1, q2) is the Hamilton product q1 * q2, which applies q2 FIRST and q1 second.
// - quaternion::rotation_axis follows the right-hand rule.

#include <algorithm>
#include <cmath>

namespace GizmoMath
{

struct Ray
{
    hlslpp::float3 origin;
    hlslpp::float3 dir; // Normalized
};

inline f32 dot3(hlslpp::float3 const& a, hlslpp::float3 const& b)
{
    return static_cast<f32>(hlslpp::dot(a, b));
}

inline f32 length3(hlslpp::float3 const& a)
{
    return static_cast<f32>(hlslpp::length(a));
}

// Builds a world-space ray through a point in normalized device coordinates (x right, y up, both in [-1, 1]).
// ndc z = 0.5 lies between the near and far plane for both regular and reversed depth, so it is always in front of the camera.
inline Ray make_ray(f32 ndc_x, f32 ndc_y, hlslpp::float4x4 const& inv_vp, hlslpp::float3 const& cam_pos)
{
    hlslpp::float4 const p = hlslpp::mul(hlslpp::float4(ndc_x, ndc_y, 0.5f, 1.0f), inv_vp);
    hlslpp::float3 const world = p.xyz / p.w;
    return Ray{ cam_pos, hlslpp::normalize(world - cam_pos) };
}

// Intersects the ray with the plane through `point` with normal `normal`. Fails when the ray is (almost) parallel to the plane
// or the hit is behind the ray origin.
inline bool intersect_plane(Ray const& ray, hlslpp::float3 const& point, hlslpp::float3 const& normal, hlslpp::float3& out_hit)
{
    f32 const denom = dot3(ray.dir, normal);
    if (std::abs(denom) < 1e-5f)
    {
        return false;
    }
    f32 const t = dot3(point - ray.origin, normal) / denom;
    if (t < 0.0f)
    {
        return false;
    }
    out_hit = ray.origin + ray.dir * t;
    return true;
}

// Returns s so that line_origin + line_dir * s is the point on the line closest to the ray.
// line_dir must be normalized. Fails when the line is (almost) parallel to the ray.
inline bool closest_point_on_line(Ray const& ray, hlslpp::float3 const& line_origin, hlslpp::float3 const& line_dir, f32& out_s)
{
    hlslpp::float3 const w = line_origin - ray.origin;
    f32 const b = dot3(line_dir, ray.dir);
    f32 const denom = 1.0f - b * b;
    if (denom < 1e-4f)
    {
        return false;
    }
    f32 const d = dot3(ray.dir, w);
    f32 const e = dot3(line_dir, w);
    out_s = (b * d - e) / denom;
    return true;
}

// Signed angle (radians) that rotates v0 onto v1 around `axis`, by the right-hand rule. v0 and v1 should lie in the plane of `axis`.
inline f32 signed_angle(hlslpp::float3 const& v0, hlslpp::float3 const& v1, hlslpp::float3 const& axis)
{
    return std::atan2(dot3(axis, hlslpp::cross(v0, v1)), dot3(v0, v1));
}

// Maps a point in arcball space (x right, y up, 1 = arcball radius) onto a virtual sphere. Inside the ball it is the sphere
// (Shoemake); outside it blends into a hyperbolic sheet (Bell) so dragging outside the ball keeps rotating smoothly.
// Returns (x, y, z) with z pointing towards the viewer, normalized.
inline hlslpp::float3 arcball_vector(f32 x, f32 y)
{
    f32 const d2 = x * x + y * y;
    f32 const z = (d2 <= 0.5f) ? std::sqrt(1.0f - d2) : 0.5f / std::sqrt(d2);
    return hlslpp::normalize(hlslpp::float3(x, y, z));
}

// Shortest rotation that turns unit vector a into unit vector b.
inline hlslpp::quaternion rotation_between(hlslpp::float3 const& a, hlslpp::float3 const& b)
{
    hlslpp::float3 const axis = hlslpp::cross(a, b);
    f32 const sin_angle = length3(axis);
    if (sin_angle < 1e-6f)
    {
        return hlslpp::quaternion::identity();
    }
    f32 const angle = std::atan2(sin_angle, dot3(a, b));
    return hlslpp::quaternion::rotation_axis(axis / sin_angle, angle);
}

// Applies a world-space rotation delta to an entity's local rotation.
// World rotation is W = parent_world * local (Hamilton, local applied first). We want W' = delta * W,
// so local' = inverse(parent_world) * delta * parent_world * local.
inline hlslpp::quaternion apply_world_rotation(hlslpp::quaternion const& local, hlslpp::quaternion const& parent_world, hlslpp::quaternion const& delta)
{
    hlslpp::quaternion const delta_in_parent = hlslpp::mul(hlslpp::mul(hlslpp::conjugate(parent_world), delta), parent_world);
    return hlslpp::normalize(hlslpp::mul(delta_in_parent, local));
}

// Splits a row-vector affine matrix (v * S * R * T) into translation, rotation and scale.
// Any shear is dropped: the rotation is orthonormalized (Gram-Schmidt), so the result is the closest TRS, not an exact match.
inline void decompose_trs(hlslpp::float4x4 const& m, hlslpp::float3& out_t, hlslpp::quaternion& out_r, hlslpp::float3& out_s)
{
    hlslpp::float3 r0(m.f32_128_0[0], m.f32_128_0[1], m.f32_128_0[2]);
    hlslpp::float3 r1(m.f32_128_1[0], m.f32_128_1[1], m.f32_128_1[2]);
    hlslpp::float3 r2(m.f32_128_2[0], m.f32_128_2[1], m.f32_128_2[2]);
    out_t = hlslpp::float3(m.f32_128_3[0], m.f32_128_3[1], m.f32_128_3[2]);

    f32 const sx = std::max(length3(r0), 1e-6f);
    hlslpp::float3 const x = r0 / sx;
    hlslpp::float3 y1 = r1 - x * dot3(r1, x);
    f32 const sy = std::max(length3(y1), 1e-6f);
    hlslpp::float3 const y = y1 / sy;
    hlslpp::float3 z = hlslpp::cross(x, y);
    // Scale along the new z axis. A negative value means the matrix was mirrored.
    f32 const sz = dot3(r2, z);

    out_s = hlslpp::float3(sx, sy, sz);
    out_r = hlslpp::normalize(hlslpp::quaternion(hlslpp::float3x3(x, y, z)));
}

} // namespace GizmoMath
