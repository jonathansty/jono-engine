#pragma once

#include "Engine/graphics/RenderWorld.h"

class EditorCameraController final
{
public:
    enum class Mode : s32
    {
        Orbit = 0,
        Free = 1
    };

    EditorCameraController() = default;
    ~EditorCameraController() = default;

    void ensure_camera(std::shared_ptr<RenderWorld> const& render_world);
    // allow_input = false still animates (e.g. a focus move) but ignores mouse and keyboard.
    void tick(std::shared_ptr<RenderWorld> const& render_world, f64 dt, bool allow_input = true);
    void reset();

    // Moves the camera so the sphere (center, radius) fills the view, keeping the current view direction.
    // Orbit mode also orbits around `center` afterwards. Animates over c_focus_duration.
    void focus(hlslpp::float3 const& center, f32 radius, RenderWorldCameraRef const& camera);

    Mode get_mode() const { return m_mode; }
    void set_mode(Mode mode) { m_mode = mode; }

private:
    void tick_orbit(std::shared_ptr<RenderWorldCamera> const& camera, f32 dt, bool allow_input);
    void tick_free(std::shared_ptr<RenderWorldCamera> const& camera, f32 dt, bool allow_input);
    void tick_focus(f32 dt);

    static constexpr f32 c_focus_duration = 0.25f;

    Mode m_mode = Mode::Orbit;

    // Orbit state
    f32 m_orbit_yaw = 0.0f;
    f32 m_orbit_pitch = -1.2f;
    f32 m_orbit_distance = 6.0f;
    hlslpp::float3 m_orbit_center{ 0.0f, 0.5f, 0.0f };

    // Free cam state
    hlslpp::float3 m_free_pos{ 0.0f, 2.0f, -6.0f };
    f32 m_free_pitch = 0.0f;
    f32 m_free_yaw = 0.0f;
    hlslpp::quaternion m_free_rot = hlslpp::quaternion::identity();

    // Focus animation (lerps from the start values to the targets)
    bool m_is_focusing = false;
    f32 m_focus_time = 0.0f;
    hlslpp::float3 m_focus_start_center{};
    hlslpp::float3 m_focus_target_center{};
    f32 m_focus_start_distance = 0.0f;
    f32 m_focus_target_distance = 0.0f;
    hlslpp::float3 m_focus_start_free_pos{};
    hlslpp::float3 m_focus_target_free_pos{};
};
