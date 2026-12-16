#include "sceneviewer.pch.h"
#include "FreeCam.h"
#include "Engine/GameEngine.h"
#include "InputManager.h"

#include <DirectXTK/Effects.h>

FreeCam::FreeCam(std::shared_ptr<RenderWorld> const& world)
  : m_world(world)
  , m_position(0.0f, 0.0f, 0.0f)
  , m_x_rotation(0)
  , m_y_rotation(0)
{
}

FreeCam::~FreeCam()
{
}

void FreeCam::tick(double delta_time)
{
    InputManager* manager = get_global_context()->m_input_manager;

    bool has_viewport_focus = GameEngine::instance()->is_viewport_focused();
    if (!has_viewport_focus)
        return;

    if (manager->is_mouse_button_pressed(SDL_BUTTON_LEFT))
    {
        manager->set_cursor_visible(false);
    }
    if (manager->is_mouse_button_released(SDL_BUTTON_LEFT))
    {
        manager->set_cursor_visible(true);
    }

    if (!manager->is_mouse_button_down(SDL_BUTTON_LEFT))
    {
        return;
    }

    int2 mouse_delta = manager->get_mouse_delta();
    std::shared_ptr<RenderWorldCamera> camera = m_world->get_view_camera();

    constexpr f32 c_rotation_speed = 1.0f;
    m_x_rotation += f32(mouse_delta.y) * f32(delta_time) * c_rotation_speed;
    m_y_rotation += f32(mouse_delta.x) * f32(delta_time) * c_rotation_speed;

    m_rotation = hlslpp::mul(quaternion::rotation_y(m_y_rotation), quaternion::rotation_x(m_x_rotation));

    float3 pos = m_position;
    float3 fwd = hlslpp::mul(Math::c_fwd, m_rotation);
    float3 right = hlslpp::mul(Math::c_right, m_rotation);

    constexpr f32 c_speed = 10.0f;
    if (manager->is_key_down(KeyCode::W))
    {
        pos += fwd * c_speed * delta_time;
    }

    if (manager->is_key_down(KeyCode::S))
    {
        pos -= fwd * c_speed * delta_time;
    }

    if (manager->is_key_down(KeyCode::D))
    {
        pos += right * c_speed * delta_time;
    }

    if (manager->is_key_down(KeyCode::A))
    {
        pos -= right * c_speed * delta_time;
    }

    if (manager->is_key_down(KeyCode::Space))
    {
        pos += Math::c_up * c_speed * delta_time;
    }

    if (manager->is_key_down(KeyCode::LControl))
    {
        pos -= Math::c_up * c_speed * delta_time;
    }
    m_position = pos;

    float4x4 world = hlslpp::mul(float4x4(m_rotation), float4x4::translation(pos));
    camera->set_world(world);
}
