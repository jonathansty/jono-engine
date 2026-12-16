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
    void tick(std::shared_ptr<RenderWorld> const& render_world, f64 dt);
    void reset();

    Mode get_mode() const { return m_mode; }
    void set_mode(Mode mode) { m_mode = mode; }

private:
    void tick_orbit(std::shared_ptr<RenderWorldCamera> const& camera, f32 dt);
    void tick_free(std::shared_ptr<RenderWorldCamera> const& camera, f32 dt);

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
};
