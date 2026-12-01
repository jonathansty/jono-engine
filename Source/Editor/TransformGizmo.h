#pragma once

#include "Engine/framework/World.h"
#include "Engine/graphics/RenderWorld.h"

class TransformGizmo final
{
public:
    enum class Mode : u8
    {
        Translate = 0,
        Rotate = 1,
        Scale = 2
    };

    enum class Space : u8
    {
        World = 0,
        Local = 1
    };

    TransformGizmo() = default;
    ~TransformGizmo() = default;

    // Draws the gizmo onto the current window's ImDrawList over [vp_min, vp_min + vp_size]
    // and manipulates the selected entity. Returns true if the entity's transform was modified.
    bool render(
        Framework::EntityHandle selected,
        RenderWorldCameraRef const& camera,
        ImVec2 vp_min,
        ImVec2 vp_size,
        bool viewport_hovered);

    Mode get_mode() const { return m_mode; }
    void set_mode(Mode mode) { m_mode = mode; }

    Space get_space() const { return m_space; }
    void set_space(Space space) { m_space = space; }

    bool is_snap_enabled() const { return m_snap_enabled; }
    void set_snap_enabled(bool enabled) { m_snap_enabled = enabled; }
    f32 get_translate_snap() const { return m_translate_snap; }
    void set_translate_snap(f32 step) { m_translate_snap = step; }

    bool is_hovered() const { return m_hovered_axis != Axis::None; }
    bool is_using() const { return m_active_axis != Axis::None; }

private:
    enum class Axis : u8
    {
        None = 0,
        X,
        Y,
        Z,
        All
    };

    static bool project_to_screen(
        hlslpp::float3 const& world_pos,
        hlslpp::float4x4 const& vp,
        ImVec2 vp_min,
        ImVec2 vp_size,
        ImVec2& out_screen);

    static f32 point_to_segment_dist_sq(ImVec2 p, ImVec2 a, ImVec2 b);

    Mode m_mode = Mode::Translate;
    Space m_space = Space::World;
    bool m_snap_enabled = false;
    f32 m_translate_snap = 0.5f;
    f32 m_rotate_snap_deg = 15.0f;
    f32 m_scale_snap = 0.1f;

    Axis m_hovered_axis = Axis::None;
    Axis m_active_axis = Axis::None;

    // Drag start state
    ImVec2 m_drag_start_mouse{};
    ImVec2 m_drag_axis_screen_dir{};
    f32 m_drag_world_scale = 1.0f;
    hlslpp::float3 m_drag_start_pos{};
    hlslpp::quaternion m_drag_start_rot = hlslpp::quaternion::identity();
    hlslpp::float3 m_drag_start_scale{ 1.0f, 1.0f, 1.0f };
    hlslpp::float3 m_drag_axis_world{};
};
