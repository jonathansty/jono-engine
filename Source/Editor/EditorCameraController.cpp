#include "editor.pch.h"
#include "EditorCameraController.h"

#include "Engine/GameEngine.h"
#include "Engine/InputManager.h"
#include "Engine/core/Math.h"

#include <algorithm>
#include <limits>

void EditorCameraController::ensure_camera(std::shared_ptr<RenderWorld> const& render_world)
{
    if (!render_world)
    {
        return;
    }

    ImVec2 const size = GameEngine::instance()->get_viewport_size();
    f32 const aspect = (size.y > 0.0f) ? (size.x / size.y) : (16.0f / 9.0f);

    if (RenderWorldCameraRef existing = render_world->get_view_camera(); existing)
    {
        if (std::abs(existing->get_aspect() - aspect) > 1e-4f)
        {
            existing->set_aspect(aspect);
        }
        return;
    }

    RenderWorldCameraRef cam = render_world->create_camera();
    render_world->set_active_camera(static_cast<u32>(render_world->get_cameras().size() - 1));

    RenderWorldCamera::CameraSettings settings{};
    settings.aspect = aspect;
    settings.far_clip = 250.0f;
    settings.near_clip = 0.5f;
    settings.fov = hlslpp::radians(hlslpp::float1(45.0f));
    settings.projection_type = RenderWorldCamera::Projection::Perspective;
    cam->set_settings(settings);

    hlslpp::float3 const unit_pos{
        std::cos(m_orbit_yaw) * std::sin(m_orbit_pitch),
        std::cos(m_orbit_pitch),
        std::sin(m_orbit_yaw) * std::sin(m_orbit_pitch)
    };
    cam->set_view(hlslpp::float4x4::look_at(m_orbit_center + m_orbit_distance * unit_pos, m_orbit_center, hlslpp::float3(0.0f, 1.0f, 0.0f)));
}

void EditorCameraController::reset()
{
    m_orbit_yaw = 0.0f;
    m_orbit_pitch = -1.2f;
    m_orbit_distance = 6.0f;
    m_orbit_center = hlslpp::float3(0.0f, 0.5f, 0.0f);

    m_free_pos = hlslpp::float3(0.0f, 2.0f, -6.0f);
    m_free_pitch = 0.0f;
    m_free_yaw = 0.0f;
    m_free_rot = hlslpp::quaternion::identity();
}

void EditorCameraController::tick(std::shared_ptr<RenderWorld> const& render_world, f64 dt, bool allow_input)
{
    if (!render_world)
    {
        return;
    }

    ensure_camera(render_world);
    RenderWorldCameraRef camera = render_world->get_view_camera();
    if (!camera)
    {
        return;
    }

    f32 const f32_dt = static_cast<f32>(dt);
    tick_focus(f32_dt);
    if (m_mode == Mode::Orbit)
    {
        tick_orbit(camera, f32_dt, allow_input);
    }
    else
    {
        tick_free(camera, f32_dt, allow_input);
    }
}

void EditorCameraController::focus(hlslpp::float3 const& center, f32 radius, RenderWorldCameraRef const& camera)
{
    radius = std::max(radius, 0.01f);

    // Distance at which a sphere of `radius` exactly fits the narrower field of view, plus some margin.
    f32 half_fov = 0.5f * (45.0f * 3.14159265f / 180.0f);
    if (camera)
    {
        half_fov = 0.5f * std::min(camera->get_vertical_fov(), camera->get_horizontal_fov());
    }
    constexpr f32 c_margin = 1.25f;
    f32 distance = (radius / std::sin(std::max(half_fov, 0.01f))) * c_margin;
    if (camera)
    {
        distance = std::max(distance, camera->get_near() + radius);
    }

    m_focus_start_center = m_orbit_center;
    m_focus_target_center = center;
    m_focus_start_distance = m_orbit_distance;
    m_focus_target_distance = std::clamp(distance, 0.1f, 1000.0f);

    hlslpp::float3 const fwd = hlslpp::mul(Math::c_fwd, m_free_rot);
    m_focus_start_free_pos = m_free_pos;
    m_focus_target_free_pos = center - fwd * distance;

    m_focus_time = 0.0f;
    m_is_focusing = true;
}

void EditorCameraController::tick_focus(f32 dt)
{
    if (!m_is_focusing)
    {
        return;
    }

    m_focus_time += dt;
    f32 const t = std::clamp(m_focus_time / c_focus_duration, 0.0f, 1.0f);
    f32 const s = t * t * (3.0f - 2.0f * t); // smoothstep

    if (m_mode == Mode::Orbit)
    {
        m_orbit_center = m_focus_start_center + (m_focus_target_center - m_focus_start_center) * s;
        m_orbit_distance = m_focus_start_distance + (m_focus_target_distance - m_focus_start_distance) * s;
    }
    else
    {
        m_free_pos = m_focus_start_free_pos + (m_focus_target_free_pos - m_focus_start_free_pos) * s;
    }

    if (t >= 1.0f)
    {
        m_is_focusing = false;
    }
}

void EditorCameraController::tick_orbit(std::shared_ptr<RenderWorldCamera> const& camera, f32 dt, bool allow_input)
{
    InputManager* input = get_global_context()->m_input_manager;
    if (!input)
    {
        return;
    }

    if (allow_input && GameEngine::instance()->is_viewport_focused())
    {
        f32 const scroll_delta = input->get_scroll_delta();
        f32 const zoom_factor = m_orbit_distance * 0.05f;
        if (scroll_delta != 0.0f)
        {
            m_orbit_distance -= scroll_delta * zoom_factor * 100.0f * dt;
            m_orbit_distance = std::clamp(m_orbit_distance, 0.1f, 1000.0f);
        }

        hlslpp::float2 const mouse_delta = hlslpp::float2(input->get_mouse_delta());
        if (input->is_mouse_button_down(SDL_BUTTON_LEFT))
        {
            m_orbit_yaw -= mouse_delta.x * dt * 0.5f;
            m_orbit_pitch += mouse_delta.y * dt * 0.5f;
        }
        m_orbit_pitch = std::clamp<f32>(
            m_orbit_pitch,
            -static_cast<f32>(M_PI) + std::numeric_limits<f32>::epsilon(),
            -std::numeric_limits<f32>::epsilon());

        if (input->is_mouse_button_down(SDL_BUTTON_RIGHT))
        {
            hlslpp::float4x4 const view = camera->get_view();
            hlslpp::float4 const right = hlslpp::mul(view, hlslpp::float4(1.0f, 0.0f, 0.0f, 0.0f)) * -static_cast<f32>(mouse_delta.x) * dt;
            hlslpp::float4 const up = hlslpp::mul(view, hlslpp::float4(0.0f, 1.0f, 0.0f, 0.0f)) * static_cast<f32>(mouse_delta.y) * dt;
            m_orbit_center += (right + up).xyz * zoom_factor;
        }

        if (input->is_key_pressed(KeyCode::Z))
        {
            reset();
        }
    }

    hlslpp::float3 const unit_pos{
        std::cos(m_orbit_yaw) * std::sin(m_orbit_pitch),
        std::cos(m_orbit_pitch),
        std::sin(m_orbit_yaw) * std::sin(m_orbit_pitch)
    };
    hlslpp::float4x4 const look = hlslpp::float4x4::look_at(m_orbit_center + m_orbit_distance * unit_pos, m_orbit_center, hlslpp::float3(0.0f, 1.0f, 0.0f));
    camera->set_view(look);
}

void EditorCameraController::tick_free(std::shared_ptr<RenderWorldCamera> const& camera, f32 dt, bool allow_input)
{
    InputManager* input = get_global_context()->m_input_manager;
    bool const has_input = allow_input && input && GameEngine::instance()->is_viewport_focused();

    if (has_input && input->is_mouse_button_pressed(SDL_BUTTON_LEFT))
    {
        input->set_cursor_visible(false);
    }
    if (input && input->is_mouse_button_released(SDL_BUTTON_LEFT))
    {
        input->set_cursor_visible(true);
    }

    // Look and move only while the left mouse button is held. The camera is still updated every frame so a focus
    // animation shows up without input.
    if (has_input && input->is_mouse_button_down(SDL_BUTTON_LEFT))
    {
        int2 const mouse_delta = input->get_mouse_delta();
        constexpr f32 c_rotation_speed = 1.0f;
        m_free_pitch += static_cast<f32>(mouse_delta.y) * dt * c_rotation_speed;
        m_free_yaw += static_cast<f32>(mouse_delta.x) * dt * c_rotation_speed;
        m_free_rot = hlslpp::mul(hlslpp::quaternion::rotation_y(m_free_yaw), hlslpp::quaternion::rotation_x(m_free_pitch));

        hlslpp::float3 const fwd = hlslpp::mul(Math::c_fwd, m_free_rot);
        hlslpp::float3 const right = hlslpp::mul(Math::c_right, m_free_rot);

        constexpr f32 c_speed = 10.0f;
        if (input->is_key_down(KeyCode::W))
        {
            m_free_pos += fwd * c_speed * dt;
        }
        if (input->is_key_down(KeyCode::S))
        {
            m_free_pos -= fwd * c_speed * dt;
        }
        if (input->is_key_down(KeyCode::D))
        {
            m_free_pos += right * c_speed * dt;
        }
        if (input->is_key_down(KeyCode::A))
        {
            m_free_pos -= right * c_speed * dt;
        }
        if (input->is_key_down(KeyCode::Space))
        {
            m_free_pos += Math::c_up * c_speed * dt;
        }
        if (input->is_key_down(KeyCode::LControl))
        {
            m_free_pos -= Math::c_up * c_speed * dt;
        }
    }

    hlslpp::float4x4 const world = hlslpp::mul(hlslpp::float4x4(m_free_rot), hlslpp::float4x4::translation(m_free_pos));
    camera->set_world(world);
}
