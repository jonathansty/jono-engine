#include "editor.pch.h"
#include "TransformGizmo.h"

#include "GizmoMath.h"

#include "Engine/core/Math.h"
#include "Engine/framework/Entity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace
{

constexpr f32 c_hit_threshold_px = 10.0f;
constexpr f32 c_center_handle_px = 8.0f;    // Radius of the centre handle (view-plane move / uniform scale)
constexpr f32 c_gizmo_screen_factor = 0.16f; // Axis length as a fraction of the camera distance
constexpr f32 c_ring_radius_factor = 0.85f;  // Rotation ring radius relative to the axis length
constexpr f32 c_view_ring_scale = 1.2f;      // Outer view ring radius relative to the axis rings (on screen)
constexpr f32 c_plane_handle_min = 0.2f;     // Plane handle square, as fractions of the axis length
constexpr f32 c_plane_handle_max = 0.45f;
constexpr f32 c_uniform_scale_px = 100.0f;   // Pixels of drag that double the size with the centre scale handle
constexpr f32 c_edge_on_threshold = 0.2f;    // |dot(axis, ray)| below this means a ring is too edge-on to intersect
constexpr int c_ring_segments = 64;
constexpr f32 c_pi = 3.14159265358979f;

ImU32 axis_color(int axis_idx, bool highlighted)
{
    if (highlighted)
    {
        return IM_COL32(255, 224, 82, 255);
    }
    switch (axis_idx)
    {
        case 0:
            return IM_COL32(235, 72, 72, 255); // X = Red
        case 1:
            return IM_COL32(82, 214, 96, 255); // Y = Green
        case 2:
            return IM_COL32(76, 146, 245, 255); // Z = Blue
        default:
            return IM_COL32(235, 235, 235, 255); // Centre / view = White
    }
}

ImU32 with_alpha(ImU32 col, u8 alpha)
{
    return (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

f32 snap_value(f32 val, f32 step)
{
    if (step <= 0.0f)
    {
        return val;
    }
    return std::round(val / step) * step;
}

hlslpp::float3 extract_row(hlslpp::float4x4 const& m, int row)
{
    switch (row)
    {
        case 0:
            return hlslpp::float3(m.f32_128_0[0], m.f32_128_0[1], m.f32_128_0[2]);
        case 1:
            return hlslpp::float3(m.f32_128_1[0], m.f32_128_1[1], m.f32_128_1[2]);
        case 2:
            return hlslpp::float3(m.f32_128_2[0], m.f32_128_2[1], m.f32_128_2[2]);
        default:
            return hlslpp::float3(m.f32_128_3[0], m.f32_128_3[1], m.f32_128_3[2]);
    }
}

f32 dist_px(ImVec2 a, ImVec2 b)
{
    f32 const dx = a.x - b.x;
    f32 const dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

// Convex quad, corners in order. Works for both windings.
bool point_in_quad(ImVec2 p, std::array<ImVec2, 4> const& q)
{
    int sign = 0;
    for (std::size_t i = 0; i < 4; ++i)
    {
        ImVec2 const a = q[i];
        ImVec2 const b = q[(i + 1) % 4];
        f32 const cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        int const s = (cross > 0.0f) ? 1 : ((cross < 0.0f) ? -1 : 0);
        if (s == 0)
        {
            continue;
        }
        if (sign == 0)
        {
            sign = s;
        }
        else if (s != sign)
        {
            return false;
        }
    }
    return true;
}

int axis_index(int handle_value, int first_value)
{
    return handle_value - first_value;
}

} // namespace

bool TransformGizmo::project_to_screen(
    hlslpp::float3 const& world_pos,
    hlslpp::float4x4 const& vp,
    ImVec2 vp_min,
    ImVec2 vp_size,
    ImVec2& out_screen)
{
    hlslpp::float4 const clip = hlslpp::mul(hlslpp::float4(world_pos, 1.0f), vp);
    f32 c[4]{};
    hlslpp::store(clip, c);
    if (c[3] <= 0.0001f)
    {
        return false;
    }

    f32 const inv_w = 1.0f / c[3];
    f32 const ndc_x = c[0] * inv_w;
    f32 const ndc_y = c[1] * inv_w;

    out_screen.x = vp_min.x + (ndc_x * 0.5f + 0.5f) * vp_size.x;
    out_screen.y = vp_min.y + (0.5f - ndc_y * 0.5f) * vp_size.y;
    return true;
}

f32 TransformGizmo::point_to_segment_dist_sq(ImVec2 p, ImVec2 a, ImVec2 b)
{
    f32 const ab_x = b.x - a.x;
    f32 const ab_y = b.y - a.y;
    f32 const ap_x = p.x - a.x;
    f32 const ap_y = p.y - a.y;
    f32 const len_sq = ab_x * ab_x + ab_y * ab_y;
    f32 t = (len_sq > 1e-6f) ? ((ap_x * ab_x + ap_y * ab_y) / len_sq) : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    f32 const cx = a.x + t * ab_x - p.x;
    f32 const cy = a.y + t * ab_y - p.y;
    return cx * cx + cy * cy;
}

bool TransformGizmo::project(FrameContext const& ctx, hlslpp::float3 const& world_pos, ImVec2& out_screen) const
{
    return project_to_screen(world_pos, ctx.vp, ctx.vp_min, ctx.vp_size, out_screen);
}

void TransformGizmo::mouse_ray(FrameContext const& ctx, ImVec2 mouse, hlslpp::float3& out_origin, hlslpp::float3& out_dir) const
{
    // Inverse of project_to_screen: pixels -> NDC (y up).
    f32 const ndc_x = ((mouse.x - ctx.vp_min.x) / ctx.vp_size.x) * 2.0f - 1.0f;
    f32 const ndc_y = 1.0f - ((mouse.y - ctx.vp_min.y) / ctx.vp_size.y) * 2.0f;
    GizmoMath::Ray const ray = GizmoMath::make_ray(ndc_x, ndc_y, ctx.inv_vp, ctx.cam_pos);
    out_origin = ray.origin;
    out_dir = ray.dir;
}

bool TransformGizmo::is_axis_visible(FrameContext const& ctx, int axis) const
{
    hlslpp::float3 const view_dir = hlslpp::normalize(ctx.origin - ctx.cam_pos);
    return std::abs(GizmoMath::dot3(ctx.axes[static_cast<std::size_t>(axis)], view_dir)) < 0.98f;
}

bool TransformGizmo::plane_handle_corners(FrameContext const& ctx, int normal_axis, std::array<ImVec2, 4>& out_corners) const
{
    hlslpp::float3 const view_dir = hlslpp::normalize(ctx.origin - ctx.cam_pos);
    hlslpp::float3 const& n = ctx.axes[static_cast<std::size_t>(normal_axis)];
    if (std::abs(GizmoMath::dot3(n, view_dir)) < 0.15f)
    {
        // Plane is seen edge-on; dragging it would be unstable.
        return false;
    }

    hlslpp::float3 const& u = ctx.axes[static_cast<std::size_t>((normal_axis + 1) % 3)];
    hlslpp::float3 const& v = ctx.axes[static_cast<std::size_t>((normal_axis + 2) % 3)];
    f32 const lo = ctx.gizmo_len * c_plane_handle_min;
    f32 const hi = ctx.gizmo_len * c_plane_handle_max;

    std::array<hlslpp::float3, 4> const corners = {
        ctx.origin + u * lo + v * lo,
        ctx.origin + u * hi + v * lo,
        ctx.origin + u * hi + v * hi,
        ctx.origin + u * lo + v * hi
    };
    for (std::size_t i = 0; i < 4; ++i)
    {
        if (!project(ctx, corners[i], out_corners[i]))
        {
            return false;
        }
    }
    return true;
}

TransformGizmo::Handle TransformGizmo::hit_test(FrameContext const& ctx, ImVec2 mouse, hlslpp::float3& out_ring_point) const
{
    f32 const center_dist = dist_px(mouse, ctx.origin_2d);

    if (m_mode == Mode::Translate || m_mode == Mode::Scale)
    {
        // The centre handle wins over the axes: every axis line starts at the centre, so the axes would otherwise always win.
        if (center_dist < c_center_handle_px)
        {
            return Handle::Center;
        }

        f32 best_dist_sq = c_hit_threshold_px * c_hit_threshold_px;
        Handle best = Handle::None;
        for (int i = 0; i < 3; ++i)
        {
            if (!is_axis_visible(ctx, i))
            {
                continue;
            }
            ImVec2 tip{};
            if (!project(ctx, ctx.origin + ctx.axes[static_cast<std::size_t>(i)] * ctx.gizmo_len, tip))
            {
                continue;
            }
            f32 const d_sq = point_to_segment_dist_sq(mouse, ctx.origin_2d, tip);
            if (d_sq < best_dist_sq)
            {
                best_dist_sq = d_sq;
                best = static_cast<Handle>(static_cast<int>(Handle::AxisX) + i);
            }
        }
        if (best != Handle::None)
        {
            return best;
        }

        if (m_mode == Mode::Translate)
        {
            for (int i = 0; i < 3; ++i)
            {
                std::array<ImVec2, 4> quad{};
                if (plane_handle_corners(ctx, i, quad) && point_in_quad(mouse, quad))
                {
                    return static_cast<Handle>(static_cast<int>(Handle::PlaneYZ) + i);
                }
            }
        }
        return Handle::None;
    }

    // Rotate: axis rings first, then the outer view ring, then the arcball area inside the rings.
    f32 best_dist_sq = c_hit_threshold_px * c_hit_threshold_px;
    Handle best = Handle::None;
    hlslpp::float3 const to_cam = hlslpp::normalize(ctx.cam_pos - ctx.origin);
    for (int i = 0; i < 3; ++i)
    {
        hlslpp::float3 const& u = ctx.axes[static_cast<std::size_t>((i + 1) % 3)];
        hlslpp::float3 const& v = ctx.axes[static_cast<std::size_t>((i + 2) % 3)];

        ImVec2 prev{};
        bool has_prev = false;
        for (int seg = 0; seg <= c_ring_segments; ++seg)
        {
            f32 const angle = (static_cast<f32>(seg) / static_cast<f32>(c_ring_segments)) * (2.0f * c_pi);
            hlslpp::float3 const offset = (u * std::cos(angle) + v * std::sin(angle)) * ctx.ring_radius;
            ImVec2 curr{};
            bool const valid = project(ctx, ctx.origin + offset, curr);
            // Only the half of the ring facing the camera can be grabbed (the back half is behind the arcball area).
            bool const front = GizmoMath::dot3(offset, to_cam) >= -0.05f * ctx.ring_radius;
            if (valid && has_prev && front)
            {
                f32 const d_sq = point_to_segment_dist_sq(mouse, prev, curr);
                if (d_sq < best_dist_sq)
                {
                    best_dist_sq = d_sq;
                    best = static_cast<Handle>(static_cast<int>(Handle::AxisX) + i);
                    out_ring_point = ctx.origin + offset;
                }
            }
            prev = curr;
            has_prev = valid;
        }
    }
    if (best != Handle::None)
    {
        return best;
    }

    if (std::abs(center_dist - ctx.ring_radius_px * c_view_ring_scale) < c_hit_threshold_px)
    {
        return Handle::ViewRing;
    }
    if (center_dist < ctx.ring_radius_px)
    {
        return Handle::Arcball;
    }
    return Handle::None;
}

void TransformGizmo::begin_drag(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse, hlslpp::float3 const& ring_point)
{
    m_drag_start_mouse = mouse;
    m_drag_origin = ctx.origin;
    m_drag_axes = ctx.axes;

    m_drag_start_pos = ent.get_local_position().xyz;
    m_drag_start_rot = ent.get_rotation();
    m_drag_start_scale = ent.get_local_scale();
    m_drag_start_world = ent.get_world_transform();

    m_drag_parent_rot = hlslpp::quaternion::identity();
    m_drag_inv_parent_world = hlslpp::float4x4::identity();
    if (Framework::EntityHandle parent = ent.get_parent(); parent.is_valid())
    {
        m_drag_parent_rot = parent->get_world_rotation();
        m_drag_inv_parent_world = hlslpp::inverse(parent->get_world_transform());
    }

    hlslpp::float3 ray_origin{};
    hlslpp::float3 ray_dir{};
    mouse_ray(ctx, mouse, ray_origin, ray_dir);
    GizmoMath::Ray const ray{ ray_origin, ray_dir };
    hlslpp::float3 const view_dir = hlslpp::normalize(ctx.origin - ctx.cam_pos);

    int const h = static_cast<int>(m_active);
    bool const is_axis = (m_active == Handle::AxisX || m_active == Handle::AxisY || m_active == Handle::AxisZ);
    bool const is_plane = (m_active == Handle::PlaneYZ || m_active == Handle::PlaneXZ || m_active == Handle::PlaneXY);

    if (m_mode == Mode::Translate)
    {
        if (is_axis)
        {
            m_drag_axis = ctx.axes[static_cast<std::size_t>(axis_index(h, static_cast<int>(Handle::AxisX)))];
            m_drag_start_param = 0.0f;
            GizmoMath::closest_point_on_line(ray, ctx.origin, m_drag_axis, m_drag_start_param);
        }
        else
        {
            m_drag_axis = is_plane ? ctx.axes[static_cast<std::size_t>(axis_index(h, static_cast<int>(Handle::PlaneYZ)))] : view_dir;
            if (!GizmoMath::intersect_plane(ray, ctx.origin, m_drag_axis, m_drag_start_hit))
            {
                m_drag_start_hit = ctx.origin;
            }
        }
    }
    else if (m_mode == Mode::Rotate)
    {
        m_drag_angle = 0.0f;
        m_drag_shown_angle = 0.0f;

        if (m_active == Handle::Arcball)
        {
            m_drag_cam_basis = { ctx.cam_right, ctx.cam_up, -ctx.cam_fwd };
            m_drag_arcball_start = GizmoMath::arcball_vector(
                (mouse.x - ctx.origin_2d.x) / ctx.ring_radius_px,
                -(mouse.y - ctx.origin_2d.y) / ctx.ring_radius_px);
            return;
        }

        m_drag_axis = (m_active == Handle::ViewRing)
            ? -view_dir
            : ctx.axes[static_cast<std::size_t>(axis_index(h, static_cast<int>(Handle::AxisX)))];

        // Preferred: intersect the mouse ray with the ring's plane and measure the angle in that plane. The ring then follows
        // the cursor exactly. When the ring is seen (almost) edge-on that plane is unusable, so drag along the ring's screen
        // tangent at the grabbed point instead.
        m_drag_use_tangent = std::abs(GizmoMath::dot3(m_drag_axis, ray.dir)) < c_edge_on_threshold;
        if (!m_drag_use_tangent)
        {
            hlslpp::float3 hit{};
            if (GizmoMath::intersect_plane(ray, ctx.origin, m_drag_axis, hit) && GizmoMath::length3(hit - ctx.origin) > 1e-4f)
            {
                m_drag_prev_vec = hit - ctx.origin;
            }
            else
            {
                m_drag_use_tangent = true;
            }
        }

        if (m_drag_use_tangent)
        {
            m_drag_tangent_dir = ImVec2(1.0f, 0.0f);
            m_drag_px_per_rad = 100.0f;

            hlslpp::float3 const radial = ring_point - ctx.origin;
            if (GizmoMath::length3(radial) > 1e-5f)
            {
                // A positive rotation moves the grabbed point along cross(axis, radial).
                hlslpp::float3 const tangent = hlslpp::normalize(hlslpp::cross(m_drag_axis, radial));
                constexpr f32 c_step_rad = 0.05f;
                ImVec2 s0{};
                ImVec2 s1{};
                if (project(ctx, ring_point, s0) && project(ctx, ring_point + tangent * (ctx.ring_radius * c_step_rad), s1))
                {
                    ImVec2 const d((s1.x - s0.x) / c_step_rad, (s1.y - s0.y) / c_step_rad);
                    f32 const len = std::sqrt(d.x * d.x + d.y * d.y);
                    if (len > 1.0f)
                    {
                        m_drag_tangent_dir = ImVec2(d.x / len, d.y / len);
                        m_drag_px_per_rad = len;
                    }
                }
            }
        }
    }
    else if (m_mode == Mode::Scale)
    {
        if (is_axis)
        {
            int const i = axis_index(h, static_cast<int>(Handle::AxisX));
            m_drag_axis = ctx.axes[static_cast<std::size_t>(i)];
            m_drag_axis_screen_dir = ImVec2(1.0f, 0.0f);
            m_drag_axis_screen_len = 100.0f;
            ImVec2 tip{};
            if (project(ctx, ctx.origin + m_drag_axis * ctx.gizmo_len, tip))
            {
                ImVec2 const d(tip.x - ctx.origin_2d.x, tip.y - ctx.origin_2d.y);
                f32 const len = std::sqrt(d.x * d.x + d.y * d.y);
                if (len > 4.0f)
                {
                    m_drag_axis_screen_dir = ImVec2(d.x / len, d.y / len);
                    m_drag_axis_screen_len = len;
                }
            }
        }
    }
}

void TransformGizmo::update_translate(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse)
{
    hlslpp::float3 ray_origin{};
    hlslpp::float3 ray_dir{};
    mouse_ray(ctx, mouse, ray_origin, ray_dir);
    GizmoMath::Ray const ray{ ray_origin, ray_dir };

    hlslpp::float3 world_delta(0.0f, 0.0f, 0.0f);
    if (m_active == Handle::AxisX || m_active == Handle::AxisY || m_active == Handle::AxisZ)
    {
        f32 s = 0.0f;
        if (!GizmoMath::closest_point_on_line(ray, m_drag_origin, m_drag_axis, s))
        {
            return; // Axis points at the camera; keep the last position.
        }
        f32 delta = s - m_drag_start_param;
        if (m_snap_enabled)
        {
            delta = snap_value(delta, m_translate_snap);
        }
        world_delta = m_drag_axis * delta;
    }
    else
    {
        hlslpp::float3 hit{};
        if (!GizmoMath::intersect_plane(ray, m_drag_origin, m_drag_axis, hit))
        {
            return;
        }
        world_delta = hit - m_drag_start_hit;
        if (m_snap_enabled)
        {
            // Snap along the gizmo's axes, so local-space moves snap in local units.
            hlslpp::float3 snapped(0.0f, 0.0f, 0.0f);
            for (std::size_t i = 0; i < 3; ++i)
            {
                snapped += m_drag_axes[i] * snap_value(GizmoMath::dot3(world_delta, m_drag_axes[i]), m_translate_snap);
            }
            world_delta = snapped;
        }
    }

    // Positions are stored relative to the parent, so bring the world-space offset into parent space.
    hlslpp::float3 const local_delta = hlslpp::mul(hlslpp::float4(world_delta, 0.0f), m_drag_inv_parent_world).xyz;
    ent.set_local_position(m_drag_start_pos + local_delta);
}

void TransformGizmo::update_rotate(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse)
{
    hlslpp::quaternion delta = hlslpp::quaternion::identity();

    if (m_active == Handle::Arcball)
    {
        hlslpp::float3 const v = GizmoMath::arcball_vector(
            (mouse.x - ctx.origin_2d.x) / ctx.ring_radius_px,
            -(mouse.y - ctx.origin_2d.y) / ctx.ring_radius_px);

        auto to_world = [this](hlslpp::float3 const& c)
        {
            return m_drag_cam_basis[0] * c.x + m_drag_cam_basis[1] * c.y + m_drag_cam_basis[2] * c.z;
        };
        delta = GizmoMath::rotation_between(
            hlslpp::normalize(to_world(m_drag_arcball_start)),
            hlslpp::normalize(to_world(v)));
    }
    else
    {
        if (m_drag_use_tangent)
        {
            ImVec2 const d(mouse.x - m_drag_start_mouse.x, mouse.y - m_drag_start_mouse.y);
            m_drag_angle = (d.x * m_drag_tangent_dir.x + d.y * m_drag_tangent_dir.y) / m_drag_px_per_rad;
        }
        else
        {
            hlslpp::float3 ray_origin{};
            hlslpp::float3 ray_dir{};
            mouse_ray(ctx, mouse, ray_origin, ray_dir);
            hlslpp::float3 hit{};
            if (GizmoMath::intersect_plane(GizmoMath::Ray{ ray_origin, ray_dir }, m_drag_origin, m_drag_axis, hit))
            {
                hlslpp::float3 const v = hit - m_drag_origin;
                if (GizmoMath::length3(v) > 1e-4f)
                {
                    // Accumulate per frame so dragging more than half a turn keeps going.
                    m_drag_angle += GizmoMath::signed_angle(m_drag_prev_vec, v, m_drag_axis);
                    m_drag_prev_vec = v;
                }
            }
        }

        f32 angle = m_drag_angle;
        if (m_snap_enabled)
        {
            f32 const step = m_rotate_snap_deg * (c_pi / 180.0f);
            angle = snap_value(angle, step);
        }
        m_drag_shown_angle = angle;
        delta = hlslpp::quaternion::rotation_axis(m_drag_axis, angle);
    }

    // All rotation handles produce a world-space delta (local-space axes are already rotated into world space).
    ent.set_rotation(GizmoMath::apply_world_rotation(m_drag_start_rot, m_drag_parent_rot, delta));
}

void TransformGizmo::update_scale([[maybe_unused]] FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse)
{
    ImVec2 const d(mouse.x - m_drag_start_mouse.x, mouse.y - m_drag_start_mouse.y);

    f32 factor = 1.0f;
    if (m_active == Handle::Center)
    {
        factor = 1.0f + (d.x - d.y) / c_uniform_scale_px;
    }
    else
    {
        // Dragging the length of the handle on screen doubles the size along that axis.
        factor = 1.0f + (d.x * m_drag_axis_screen_dir.x + d.y * m_drag_axis_screen_dir.y) / m_drag_axis_screen_len;
    }
    if (m_snap_enabled)
    {
        factor = 1.0f + snap_value(factor - 1.0f, m_scale_snap);
    }
    factor = std::max(0.01f, factor);

    if (m_active == Handle::Center)
    {
        // Uniform scale is the same in local and world space.
        ent.set_local_scale(m_drag_start_scale * factor);
        return;
    }

    int const i = axis_index(static_cast<int>(m_active), static_cast<int>(Handle::AxisX));
    if (m_space == Space::Local)
    {
        f32 sc[4]{};
        hlslpp::store(m_drag_start_scale, sc);
        sc[i] *= factor;
        ent.set_local_scale(hlslpp::float3(sc[0], sc[1], sc[2]));
        return;
    }

    // World space: scale the start world matrix along a world axis around the gizmo origin, then bring it back into parent
    // space and split it into TRS. A rotated object scaled along a world axis would need shear, which TRS can't store, so the
    // shear is dropped (decompose_trs). For an unrotated object this is exact.
    f32 s[3] = { 1.0f, 1.0f, 1.0f };
    s[i] = factor;
    hlslpp::float4x4 const scale_about_origin = hlslpp::mul(
        hlslpp::mul(hlslpp::float4x4::translation(-m_drag_origin), hlslpp::float4x4::scale(s[0], s[1], s[2])),
        hlslpp::float4x4::translation(m_drag_origin));
    hlslpp::float4x4 const new_local = hlslpp::mul(hlslpp::mul(m_drag_start_world, scale_about_origin), m_drag_inv_parent_world);

    hlslpp::float3 t{};
    hlslpp::quaternion r = hlslpp::quaternion::identity();
    hlslpp::float3 sc{};
    GizmoMath::decompose_trs(new_local, t, r, sc);
    ent.set_rotation(r);
    ent.set_local_scale(sc);
}

void TransformGizmo::update_drag(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse)
{
    switch (m_mode)
    {
        case Mode::Translate:
            update_translate(ctx, ent, mouse);
            break;
        case Mode::Rotate:
            update_rotate(ctx, ent, mouse);
            break;
        case Mode::Scale:
            update_scale(ctx, ent, mouse);
            break;
    }
}

void TransformGizmo::draw(FrameContext const& ctx, ImDrawList* dl) const
{
    Handle const highlight = (m_active != Handle::None) ? m_active : m_hovered;
    char const* axis_labels[3] = { "X", "Y", "Z" };

    if (m_mode == Mode::Translate || m_mode == Mode::Scale)
    {
        if (m_mode == Mode::Translate)
        {
            for (int i = 0; i < 3; ++i)
            {
                std::array<ImVec2, 4> quad{};
                if (!plane_handle_corners(ctx, i, quad))
                {
                    continue;
                }
                bool const hi = (highlight == static_cast<Handle>(static_cast<int>(Handle::PlaneYZ) + i));
                ImU32 const col = axis_color(i, hi);
                dl->AddQuadFilled(quad[0], quad[1], quad[2], quad[3], with_alpha(col, hi ? 140 : 70));
                dl->AddQuad(quad[0], quad[1], quad[2], quad[3], col, 1.0f);
            }
        }

        for (int i = 0; i < 3; ++i)
        {
            if (!is_axis_visible(ctx, i))
            {
                continue;
            }
            ImVec2 tip{};
            if (!project(ctx, ctx.origin + ctx.axes[static_cast<std::size_t>(i)] * ctx.gizmo_len, tip))
            {
                continue;
            }

            bool const hi = (highlight == static_cast<Handle>(static_cast<int>(Handle::AxisX) + i));
            ImU32 const col = axis_color(i, hi);
            dl->AddLine(ctx.origin_2d, tip, col, hi ? 3.5f : 2.5f);

            ImVec2 dir(tip.x - ctx.origin_2d.x, tip.y - ctx.origin_2d.y);
            f32 const len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            if (len > 4.0f)
            {
                dir.x /= len;
                dir.y /= len;
                ImVec2 const perp(-dir.y, dir.x);

                if (m_mode == Mode::Translate)
                {
                    ImVec2 const p0(tip.x + dir.x * 8.0f, tip.y + dir.y * 8.0f);
                    ImVec2 const p1(tip.x - dir.x * 4.0f + perp.x * 5.0f, tip.y - dir.y * 4.0f + perp.y * 5.0f);
                    ImVec2 const p2(tip.x - dir.x * 4.0f - perp.x * 5.0f, tip.y - dir.y * 4.0f - perp.y * 5.0f);
                    dl->AddTriangleFilled(p0, p1, p2, col);
                }
                else
                {
                    dl->AddRectFilled(ImVec2(tip.x - 4.5f, tip.y - 4.5f), ImVec2(tip.x + 4.5f, tip.y + 4.5f), col);
                }

                dl->AddText(ImVec2(tip.x + dir.x * 12.0f - 4.0f, tip.y + dir.y * 12.0f - 7.0f), col, axis_labels[i]);
            }
        }

        bool const center_hi = (highlight == Handle::Center);
        ImU32 const center_col = axis_color(3, center_hi);
        if (m_mode == Mode::Translate)
        {
            // Ring = "move in the view plane".
            dl->AddCircleFilled(ctx.origin_2d, c_center_handle_px - 1.0f, with_alpha(center_col, center_hi ? 120 : 50));
            dl->AddCircle(ctx.origin_2d, c_center_handle_px - 1.0f, center_col, 0, 2.0f);
        }
        else
        {
            f32 const half = c_center_handle_px - 2.0f;
            dl->AddRectFilled(ImVec2(ctx.origin_2d.x - half, ctx.origin_2d.y - half), ImVec2(ctx.origin_2d.x + half, ctx.origin_2d.y + half), center_col);
        }
        return;
    }

    // Rotate
    bool const arcball_hi = (highlight == Handle::Arcball);
    dl->AddCircleFilled(ctx.origin_2d, ctx.ring_radius_px, IM_COL32(255, 255, 255, arcball_hi ? 40 : 12), c_ring_segments);

    hlslpp::float3 const to_cam = hlslpp::normalize(ctx.cam_pos - ctx.origin);
    for (int i = 0; i < 3; ++i)
    {
        bool const hi = (highlight == static_cast<Handle>(static_cast<int>(Handle::AxisX) + i));
        ImU32 const col = axis_color(i, hi);
        f32 const thickness = hi ? 3.5f : 2.2f;

        hlslpp::float3 const& u = ctx.axes[static_cast<std::size_t>((i + 1) % 3)];
        hlslpp::float3 const& v = ctx.axes[static_cast<std::size_t>((i + 2) % 3)];

        ImVec2 prev{};
        bool has_prev = false;
        for (int seg = 0; seg <= c_ring_segments; ++seg)
        {
            f32 const angle = (static_cast<f32>(seg) / static_cast<f32>(c_ring_segments)) * (2.0f * c_pi);
            hlslpp::float3 const offset = (u * std::cos(angle) + v * std::sin(angle)) * ctx.ring_radius;
            ImVec2 curr{};
            bool const valid = project(ctx, ctx.origin + offset, curr);
            if (valid && has_prev)
            {
                // Back half of the ring is faded so the visible side reads clearly.
                bool const front = GizmoMath::dot3(offset, to_cam) >= -0.05f * ctx.ring_radius;
                dl->AddLine(prev, curr, front ? col : with_alpha(col, 60), front ? thickness : 1.5f);
            }
            prev = curr;
            has_prev = valid;
        }
    }

    bool const view_hi = (highlight == Handle::ViewRing);
    dl->AddCircle(ctx.origin_2d, ctx.ring_radius_px * c_view_ring_scale, view_hi ? axis_color(3, true) : IM_COL32(220, 220, 220, 200), c_ring_segments, view_hi ? 3.0f : 2.0f);
    dl->AddCircleFilled(ctx.origin_2d, 3.0f, IM_COL32(235, 235, 235, 220));

    // Show the angle while dragging a ring.
    if (m_active != Handle::None && m_active != Handle::Arcball)
    {
        char label[32];
        std::snprintf(label, sizeof(label), "%.1f deg", m_drag_shown_angle * (180.0f / c_pi));
        ImVec2 const mouse = ImGui::GetMousePos();
        dl->AddText(ImVec2(mouse.x + 16.0f, mouse.y + 8.0f), IM_COL32(255, 255, 255, 255), label);
    }
}

bool TransformGizmo::render(
    Framework::EntityHandle selected,
    RenderWorldCameraRef const& camera,
    ImVec2 vp_min,
    ImVec2 vp_size,
    bool viewport_hovered)
{
    m_hovered = Handle::None;

    if (!selected.is_valid() || !camera || vp_size.x < 1.0f || vp_size.y < 1.0f)
    {
        m_active = Handle::None;
        return false;
    }

    Framework::Entity* ent = selected.get();
    if (!ent || !ent->get_parent().is_valid())
    {
        // Don't draw gizmo on the implicit Root entity
        m_active = Handle::None;
        return false;
    }

    FrameContext ctx{};
    ctx.vp = hlslpp::mul(camera->get_view(), camera->get_proj());
    ctx.inv_vp = hlslpp::inverse(ctx.vp);
    ctx.vp_min = vp_min;
    ctx.vp_size = vp_size;

    // Camera world matrix rows are its right / up / forward axes and its position (row vectors, left-handed look_at).
    hlslpp::float4x4 const& cam_world = camera->get_world();
    ctx.cam_right = hlslpp::normalize(extract_row(cam_world, 0));
    ctx.cam_up = hlslpp::normalize(extract_row(cam_world, 1));
    ctx.cam_fwd = hlslpp::normalize(extract_row(cam_world, 2));
    ctx.cam_pos = camera->get_position();

    hlslpp::float4x4 const world_mat = ent->get_world_transform();
    ctx.origin = extract_row(world_mat, 3);

    if (!project(ctx, ctx.origin, ctx.origin_2d))
    {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            m_active = Handle::None;
        }
        return false;
    }

    f32 const cam_dist = std::max(0.5f, GizmoMath::length3(ctx.origin - ctx.cam_pos));
    ctx.gizmo_len = cam_dist * c_gizmo_screen_factor;
    ctx.ring_radius = ctx.gizmo_len * c_ring_radius_factor;
    ImVec2 ring_edge{};
    ctx.ring_radius_px = project(ctx, ctx.origin + ctx.cam_right * ctx.ring_radius, ring_edge)
        ? std::max(8.0f, dist_px(ring_edge, ctx.origin_2d))
        : 50.0f;

    // Gizmo basis: world axes, or the entity's axes in world space (parent rotation included).
    ctx.axes = {
        hlslpp::float3(1.0f, 0.0f, 0.0f),
        hlslpp::float3(0.0f, 1.0f, 0.0f),
        hlslpp::float3(0.0f, 0.0f, 1.0f)
    };
    if (m_space == Space::Local)
    {
        hlslpp::quaternion const q = ent->get_world_rotation();
        for (hlslpp::float3& axis : ctx.axes)
        {
            axis = hlslpp::normalize(hlslpp::mul(axis, q));
        }
    }

    ImVec2 const mouse = ImGui::GetMousePos();

    bool modified = false;
    if (m_active == Handle::None)
    {
        hlslpp::float3 ring_point = ctx.origin;
        if (viewport_hovered)
        {
            m_hovered = hit_test(ctx, mouse, ring_point);
        }

        if (m_hovered != Handle::None && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            m_active = m_hovered;
            begin_drag(ctx, *ent, mouse, ring_point);
        }
    }
    else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        m_active = Handle::None;
    }
    else
    {
        update_drag(ctx, *ent, mouse);
        modified = true;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(vp_min, ImVec2(vp_min.x + vp_size.x, vp_min.y + vp_size.y), true);
    draw(ctx, dl);
    dl->PopClipRect();

    return modified;
}
