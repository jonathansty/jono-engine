#include "editor.pch.h"
#include "TransformGizmo.h"

#include "Engine/core/Math.h"
#include "Engine/framework/Entity.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{

constexpr f32 c_hit_threshold_px = 10.0f;
constexpr f32 c_gizmo_screen_factor = 0.16f;
constexpr int c_ring_segments = 48;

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
            return IM_COL32(235, 235, 235, 255); // All = White
    }
}

f32 snap_value(f32 val, f32 step)
{
    if (step <= 0.0f)
    {
        return val;
    }
    return std::round(val / step) * step;
}

hlslpp::float3 extract_translation(hlslpp::float4x4 const& m)
{
    return hlslpp::float3(m.f32_128_3[0], m.f32_128_3[1], m.f32_128_3[2]);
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

bool TransformGizmo::render(
    Framework::EntityHandle selected,
    RenderWorldCameraRef const& camera,
    ImVec2 vp_min,
    ImVec2 vp_size,
    bool viewport_hovered)
{
    m_hovered_axis = Axis::None;

    if (!selected.is_valid() || !camera || vp_size.x < 1.0f || vp_size.y < 1.0f)
    {
        m_active_axis = Axis::None;
        return false;
    }

    Framework::Entity* ent = selected.get();
    if (!ent || !ent->get_parent().is_valid())
    {
        // Don't draw gizmo on the implicit Root entity
        m_active_axis = Axis::None;
        return false;
    }

    hlslpp::float4x4 const vp = hlslpp::mul(camera->get_view(), camera->get_proj());
    hlslpp::float4x4 const world_mat = ent->get_world_transform();
    hlslpp::float3 const origin = extract_translation(world_mat);

    ImVec2 origin_2d{};
    if (!project_to_screen(origin, vp, vp_min, vp_size, origin_2d))
    {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            m_active_axis = Axis::None;
        }
        return false;
    }

    hlslpp::float3 const cam_pos = camera->get_position();
    f32 const cam_dist = std::max(0.5f, static_cast<f32>(hlslpp::length(origin - cam_pos)));
    f32 const gizmo_len = cam_dist * c_gizmo_screen_factor;

    // Build basis axes (World or Local)
    std::array<hlslpp::float3, 3> axes = {
        hlslpp::float3(1.0f, 0.0f, 0.0f),
        hlslpp::float3(0.0f, 1.0f, 0.0f),
        hlslpp::float3(0.0f, 0.0f, 1.0f)
    };
    if (m_space == Space::Local)
    {
        hlslpp::quaternion const q = ent->get_rotation();
        axes[0] = hlslpp::normalize(hlslpp::mul(axes[0], q));
        axes[1] = hlslpp::normalize(hlslpp::mul(axes[1], q));
        axes[2] = hlslpp::normalize(hlslpp::mul(axes[2], q));
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(vp_min, ImVec2(vp_min.x + vp_size.x, vp_min.y + vp_size.y), true);

    ImVec2 const mouse = ImGui::GetMousePos();
    f32 best_dist_sq = c_hit_threshold_px * c_hit_threshold_px;
    Axis hit_axis = Axis::None;
    ImVec2 hit_screen_dir{ 1.0f, 0.0f };

    std::array<ImVec2, 3> tips_2d{};
    std::array<bool, 3> tip_valid{};

    if (m_mode == Mode::Translate || m_mode == Mode::Scale)
    {
        // Hit-test center uniform scale handle first in Scale mode
        if (m_mode == Mode::Scale)
        {
            f32 const dx = mouse.x - origin_2d.x;
            f32 const dy = mouse.y - origin_2d.y;
            f32 const d_sq = dx * dx + dy * dy;
            if (d_sq < best_dist_sq)
            {
                best_dist_sq = d_sq;
                hit_axis = Axis::All;
                hit_screen_dir = ImVec2(1.0f, -1.0f);
            }
        }

        for (int i = 0; i < 3; ++i)
        {
            hlslpp::float3 const tip = origin + axes[static_cast<std::size_t>(i)] * gizmo_len;
            tip_valid[static_cast<std::size_t>(i)] = project_to_screen(tip, vp, vp_min, vp_size, tips_2d[static_cast<std::size_t>(i)]);
            if (!tip_valid[static_cast<std::size_t>(i)])
            {
                continue;
            }

            f32 const d_sq = point_to_segment_dist_sq(mouse, origin_2d, tips_2d[static_cast<std::size_t>(i)]);
            if (d_sq < best_dist_sq)
            {
                best_dist_sq = d_sq;
                hit_axis = static_cast<Axis>(static_cast<u8>(Axis::X) + i);

                ImVec2 dir(tips_2d[static_cast<std::size_t>(i)].x - origin_2d.x, tips_2d[static_cast<std::size_t>(i)].y - origin_2d.y);
                f32 const len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
                hit_screen_dir = (len > 1e-4f) ? ImVec2(dir.x / len, dir.y / len) : ImVec2(1.0f, 0.0f);
            }
        }
    }
    else if (m_mode == Mode::Rotate)
    {
        f32 const radius = gizmo_len * 0.85f;
        for (int i = 0; i < 3; ++i)
        {
            hlslpp::float3 const& u = axes[static_cast<std::size_t>((i + 1) % 3)];
            hlslpp::float3 const& v = axes[static_cast<std::size_t>((i + 2) % 3)];

            ImVec2 prev{};
            bool has_prev = false;
            for (int seg = 0; seg <= c_ring_segments; ++seg)
            {
                f32 const angle = (static_cast<f32>(seg) / static_cast<f32>(c_ring_segments)) * (2.0f * static_cast<f32>(M_PI));
                hlslpp::float3 const p3 = origin + (u * std::cos(angle) + v * std::sin(angle)) * radius;
                ImVec2 curr{};
                bool const valid = project_to_screen(p3, vp, vp_min, vp_size, curr);
                if (valid && has_prev)
                {
                    f32 const d_sq = point_to_segment_dist_sq(mouse, prev, curr);
                    if (d_sq < best_dist_sq)
                    {
                        best_dist_sq = d_sq;
                        hit_axis = static_cast<Axis>(static_cast<u8>(Axis::X) + i);
                    }
                }
                prev = curr;
                has_prev = valid;
            }
        }
    }

    if (viewport_hovered && m_active_axis == Axis::None)
    {
        m_hovered_axis = hit_axis;
    }

    // Begin / Continue / End drag
    bool modified = false;
    if (m_active_axis == Axis::None)
    {
        if (viewport_hovered && m_hovered_axis != Axis::None && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            m_active_axis = m_hovered_axis;
            m_drag_start_mouse = mouse;
            m_drag_axis_screen_dir = hit_screen_dir;
            m_drag_world_scale = gizmo_len;
            f32 p[4]{};
            hlslpp::store(ent->get_local_position(), p);
            m_drag_start_pos = hlslpp::float3(p[0], p[1], p[2]);
            m_drag_start_rot = ent->get_rotation();
            f32 sc[4]{};
            hlslpp::store(ent->get_local_scale(), sc);
            m_drag_start_scale = hlslpp::float3(sc[0], sc[1], sc[2]);

            if (m_active_axis != Axis::All)
            {
                int const axis_i = static_cast<int>(m_active_axis) - static_cast<int>(Axis::X);
                m_drag_axis_world = axes[static_cast<std::size_t>(axis_i)];
            }
        }
    }
    else
    {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            m_active_axis = Axis::None;
        }
        else
        {
            ImVec2 const delta_mouse(mouse.x - m_drag_start_mouse.x, mouse.y - m_drag_start_mouse.y);
            if (m_mode == Mode::Translate)
            {
                f32 const px_proj = delta_mouse.x * m_drag_axis_screen_dir.x + delta_mouse.y * m_drag_axis_screen_dir.y;
                f32 world_delta = (px_proj / 90.0f) * m_drag_world_scale;
                if (m_snap_enabled)
                {
                    world_delta = snap_value(world_delta, m_translate_snap);
                }

                hlslpp::float3 world_offset = m_drag_axis_world * world_delta;
                hlslpp::float3 local_offset = world_offset;
                if (Framework::EntityHandle parent = ent->get_parent(); parent.is_valid())
                {
                    hlslpp::float4x4 const inv_parent = hlslpp::inverse(parent->get_world_transform());
                    local_offset = hlslpp::mul(hlslpp::float4(world_offset, 0.0f), inv_parent).xyz;
                }

                hlslpp::float3 const new_pos = m_drag_start_pos + local_offset;
                ent->set_local_position(new_pos);
                modified = true;
            }
            else if (m_mode == Mode::Rotate)
            {
                f32 const angle_deg = (delta_mouse.x - delta_mouse.y) * 0.5f;
                f32 const final_deg = m_snap_enabled ? snap_value(angle_deg, m_rotate_snap_deg) : angle_deg;
                f32 const final_rad = final_deg * (static_cast<f32>(M_PI) / 180.0f);

                hlslpp::quaternion const delta_q = hlslpp::quaternion::rotation_axis(m_drag_axis_world, final_rad);
                ent->set_rotation(hlslpp::normalize(hlslpp::mul(m_drag_start_rot, delta_q)));
                modified = true;
            }
            else if (m_mode == Mode::Scale)
            {
                f32 const px_proj = (m_active_axis == Axis::All)
                    ? (delta_mouse.x - delta_mouse.y)
                    : (delta_mouse.x * m_drag_axis_screen_dir.x + delta_mouse.y * m_drag_axis_screen_dir.y);
                f32 delta_s = px_proj * 0.01f;
                if (m_snap_enabled)
                {
                    delta_s = snap_value(delta_s, m_scale_snap);
                }

                f32 sc[4]{};
                hlslpp::store(m_drag_start_scale, sc);
                if (m_active_axis == Axis::All)
                {
                    sc[0] = std::max(0.01f, sc[0] + delta_s);
                    sc[1] = std::max(0.01f, sc[1] + delta_s);
                    sc[2] = std::max(0.01f, sc[2] + delta_s);
                }
                else
                {
                    int const axis_i = static_cast<int>(m_active_axis) - static_cast<int>(Axis::X);
                    sc[axis_i] = std::max(0.01f, sc[axis_i] + delta_s);
                }
                ent->set_local_scale(hlslpp::float3(sc[0], sc[1], sc[2]));
                modified = true;
            }
        }
    }

    // Draw gizmo geometry
    Axis const visual_highlight = (m_active_axis != Axis::None) ? m_active_axis : m_hovered_axis;
    char const* axis_labels[3] = { "X", "Y", "Z" };

    if (m_mode == Mode::Translate || m_mode == Mode::Scale)
    {
        for (int i = 0; i < 3; ++i)
        {
            if (!tip_valid[static_cast<std::size_t>(i)])
            {
                continue;
            }

            Axis const this_axis = static_cast<Axis>(static_cast<u8>(Axis::X) + i);
            bool const hi = (visual_highlight == this_axis);
            ImU32 const col = axis_color(i, hi);
            f32 const thickness = hi ? 3.5f : 2.5f;

            ImVec2 const tip = tips_2d[static_cast<std::size_t>(i)];
            dl->AddLine(origin_2d, tip, col, thickness);

            ImVec2 dir(tip.x - origin_2d.x, tip.y - origin_2d.y);
            f32 const len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            if (len > 4.0f)
            {
                dir.x /= len;
                dir.y /= len;
                ImVec2 const perp(-dir.y, dir.x);

                if (m_mode == Mode::Translate)
                {
                    // Filled arrowhead
                    ImVec2 const p0(tip.x + dir.x * 8.0f, tip.y + dir.y * 8.0f);
                    ImVec2 const p1(tip.x - dir.x * 4.0f + perp.x * 5.0f, tip.y - dir.y * 4.0f + perp.y * 5.0f);
                    ImVec2 const p2(tip.x - dir.x * 4.0f - perp.x * 5.0f, tip.y - dir.y * 4.0f - perp.y * 5.0f);
                    dl->AddTriangleFilled(p0, p1, p2, col);
                }
                else
                {
                    // Square end-cap for Scale
                    dl->AddRectFilled(ImVec2(tip.x - 4.5f, tip.y - 4.5f), ImVec2(tip.x + 4.5f, tip.y + 4.5f), col);
                }

                dl->AddText(ImVec2(tip.x + dir.x * 12.0f - 4.0f, tip.y + dir.y * 12.0f - 7.0f), col, axis_labels[i]);
            }
        }

        // Center dot / uniform scale handle
        bool const center_hi = (visual_highlight == Axis::All);
        dl->AddCircleFilled(origin_2d, m_mode == Mode::Scale ? 6.0f : 4.5f, axis_color(3, center_hi));
    }
    else if (m_mode == Mode::Rotate)
    {
        f32 const radius = gizmo_len * 0.85f;
        for (int i = 0; i < 3; ++i)
        {
            Axis const this_axis = static_cast<Axis>(static_cast<u8>(Axis::X) + i);
            bool const hi = (visual_highlight == this_axis);
            ImU32 const col = axis_color(i, hi);
            f32 const thickness = hi ? 3.5f : 2.2f;

            hlslpp::float3 const& u = axes[static_cast<std::size_t>((i + 1) % 3)];
            hlslpp::float3 const& v = axes[static_cast<std::size_t>((i + 2) % 3)];

            ImVec2 prev{};
            bool has_prev = false;
            for (int seg = 0; seg <= c_ring_segments; ++seg)
            {
                f32 const angle = (static_cast<f32>(seg) / static_cast<f32>(c_ring_segments)) * (2.0f * static_cast<f32>(M_PI));
                hlslpp::float3 const p3 = origin + (u * std::cos(angle) + v * std::sin(angle)) * radius;
                ImVec2 curr{};
                bool const valid = project_to_screen(p3, vp, vp_min, vp_size, curr);
                if (valid && has_prev)
                {
                    dl->AddLine(prev, curr, col, thickness);
                }
                prev = curr;
                has_prev = valid;
            }
        }
        dl->AddCircleFilled(origin_2d, 4.0f, IM_COL32(235, 235, 235, 220));
    }

    dl->PopClipRect();
    return modified;
}
