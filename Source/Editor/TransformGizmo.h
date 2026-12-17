#pragma once

#include "Engine/framework/World.h"
#include "Engine/graphics/RenderWorld.h"

#include <array>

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

    bool is_hovered() const { return m_hovered != Handle::None; }
    bool is_using() const { return m_active != Handle::None; }

private:
    // Every grabbable part of the gizmo. Which ones exist depends on the mode.
    enum class Handle : u8
    {
        None = 0,
        AxisX,   // Translate / Rotate ring / Scale along one axis
        AxisY,
        AxisZ,
        PlaneYZ, // Translate in the plane whose normal is X
        PlaneXZ, // ... normal Y
        PlaneXY, // ... normal Z
        Center,  // Translate: move in the view plane. Scale: uniform scale.
        ViewRing, // Rotate around the camera's view direction
        Arcball   // Rotate freely by grabbing inside the rotation gizmo
    };

    // Everything about the camera and the selected entity that one frame of the gizmo needs.
    struct FrameContext
    {
        hlslpp::float4x4 vp;
        hlslpp::float4x4 inv_vp;
        hlslpp::float3 cam_pos;
        hlslpp::float3 cam_right;
        hlslpp::float3 cam_up;
        hlslpp::float3 cam_fwd;
        hlslpp::float3 origin;
        ImVec2 origin_2d;
        ImVec2 vp_min;
        ImVec2 vp_size;
        f32 gizmo_len = 1.0f;     // World-space length of an axis handle
        f32 ring_radius = 1.0f;   // World-space radius of the rotation rings
        f32 ring_radius_px = 1.0f; // Screen-space radius of the rotation rings
        std::array<hlslpp::float3, 3> axes;
    };

    static bool project_to_screen(
        hlslpp::float3 const& world_pos,
        hlslpp::float4x4 const& vp,
        ImVec2 vp_min,
        ImVec2 vp_size,
        ImVec2& out_screen);

    static f32 point_to_segment_dist_sq(ImVec2 p, ImVec2 a, ImVec2 b);

    bool project(FrameContext const& ctx, hlslpp::float3 const& world_pos, ImVec2& out_screen) const;
    void mouse_ray(FrameContext const& ctx, ImVec2 mouse, hlslpp::float3& out_origin, hlslpp::float3& out_dir) const;

    // Corners of the translate plane handle with normal axis `normal_axis`. Returns false if it should be hidden.
    bool plane_handle_corners(FrameContext const& ctx, int normal_axis, std::array<ImVec2, 4>& out_corners) const;
    // Whether an axis handle is shown. Hidden when it points (almost) straight at the camera.
    bool is_axis_visible(FrameContext const& ctx, int axis) const;

    Handle hit_test(FrameContext const& ctx, ImVec2 mouse, hlslpp::float3& out_ring_point) const;
    void begin_drag(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse, hlslpp::float3 const& ring_point);
    void update_drag(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse);
    void update_translate(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse);
    void update_rotate(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse);
    void update_scale(FrameContext const& ctx, Framework::Entity& ent, ImVec2 mouse);

    void draw(FrameContext const& ctx, ImDrawList* dl) const;

    Mode m_mode = Mode::Translate;
    Space m_space = Space::World;
    bool m_snap_enabled = false;
    f32 m_translate_snap = 0.5f;
    f32 m_rotate_snap_deg = 15.0f;
    f32 m_scale_snap = 0.1f;

    Handle m_hovered = Handle::None;
    Handle m_active = Handle::None;

    // Drag start state. Everything is computed from the start values each frame so nothing drifts.
    ImVec2 m_drag_start_mouse{};
    hlslpp::float3 m_drag_origin{};                 // Gizmo origin (world) when the drag started
    hlslpp::float3 m_drag_axis{};                   // World-space axis or plane normal of the active handle
    std::array<hlslpp::float3, 3> m_drag_axes{};    // Gizmo basis when the drag started (for snapping)
    f32 m_drag_start_param = 0.0f;                  // Axis translate: closest-point parameter at the start
    hlslpp::float3 m_drag_start_hit{};              // Plane translate / ring rotate: plane hit at the start
    hlslpp::float3 m_drag_prev_vec{};               // Ring rotate: previous vector from origin to plane hit
    bool m_drag_use_tangent = false;                // Ring rotate: ring is edge-on, use the screen tangent instead
    ImVec2 m_drag_tangent_dir{};                    // Ring rotate (tangent): screen direction of a positive rotation
    f32 m_drag_px_per_rad = 100.0f;                 // Ring rotate (tangent): pixels per radian
    f32 m_drag_angle = 0.0f;                        // Ring rotate: accumulated angle (radians, unsnapped)
    f32 m_drag_shown_angle = 0.0f;                  // Ring rotate: angle that was applied (snapped), for the label
    hlslpp::float3 m_drag_arcball_start{};          // Arcball: start vector in camera space
    std::array<hlslpp::float3, 3> m_drag_cam_basis{}; // Arcball: camera right / up / towards-viewer at the start
    ImVec2 m_drag_axis_screen_dir{};                // Scale: screen direction of the axis
    f32 m_drag_axis_screen_len = 1.0f;              // Scale: screen length of the axis handle

    hlslpp::float3 m_drag_start_pos{};
    hlslpp::quaternion m_drag_start_rot = hlslpp::quaternion::identity();
    hlslpp::float3 m_drag_start_scale{ 1.0f, 1.0f, 1.0f };
    hlslpp::quaternion m_drag_parent_rot = hlslpp::quaternion::identity();
    hlslpp::float4x4 m_drag_start_world = hlslpp::float4x4::identity();
    hlslpp::float4x4 m_drag_inv_parent_world = hlslpp::float4x4::identity();
};
