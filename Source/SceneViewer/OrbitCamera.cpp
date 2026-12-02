#include "sceneviewer.pch.h"
#include "OrbitCamera.h"
#include "Engine/GameEngine.h"
#include "InputManager.h"
#include <algorithm>

OrbitCamera::OrbitCamera(std::shared_ptr<RenderWorld> const& world)
  : m_timer(0.0f)
  , m_zoom(2.0f)
  , m_up_timer(0.0f)
  , m_center()
  , m_world(world)
{
}

OrbitCamera::~OrbitCamera()
{
}

void OrbitCamera::tick(double dt)
{
    f32 f32_dt = (f32)dt;
    InputManager* input_manager = get_global_context()->m_input_manager;

    std::shared_ptr<RenderWorldCamera> camera = m_world->get_view_camera();

    // Handle the input
    {
        if (input_manager->is_key_pressed(KeyCode::Right))
        {
            m_timer -= 0.5f;
        }
        if (input_manager->is_key_pressed(KeyCode::Left))
        {
            m_timer += 0.5f;
        }
    }

    bool has_viewport_focus = GameEngine::instance()->is_viewport_focused();
    if (has_viewport_focus)
    {
        f32 scroll_delta = input_manager->get_scroll_delta();
        f32 zoom_factor = m_zoom * 0.05f;
        if (scroll_delta != 0)
        {
            m_zoom -= scroll_delta * (zoom_factor) * 100.0f * f32_dt;
            m_zoom = std::clamp(m_zoom, 0.01f, 1000.0f);
        }

        // Rotate camera
        float2 mouse_delta = float2(input_manager->get_mouse_delta());
        if (input_manager->is_mouse_button_down(SDL_BUTTON_LEFT))
        {
            m_timer -= mouse_delta.x * f32_dt * 0.5f;
            m_up_timer += mouse_delta.y * f32_dt * 0.5f;
        }
        m_up_timer = std::clamp<f32>(m_up_timer, -static_cast<f32>(M_PI) + std::numeric_limits<f32>::epsilon(), -std::numeric_limits<f32>::epsilon());

        // pan
        float3 pos = camera->get_position();

        float3 local_pan = float3(0.0f, 0.0f, 0.0f);
        if (input_manager->is_mouse_button_down(SDL_BUTTON_RIGHT))
        {
            float4x4 view = camera->get_view();

            float4 right = hlslpp::mul(view, float4(1.0, 0.0, 0.0, 0.0)) * -(f32)mouse_delta.x * f32_dt;
            float4 up = hlslpp::mul(view, float4(0.0, 1.0, 0.0, 0.0)) * (f32)mouse_delta.y * f32_dt;

            local_pan = (right + up).xyz * zoom_factor;
        }
        m_center += local_pan;

        if (input_manager->is_key_pressed(KeyCode::Z))
        {
            LOG_INFO(Input, "Resetting view.");
            m_timer = 0.0f;
            m_up_timer = 0.0f;
            m_center = float3(0.0, 0.0, 0.0);
        }
    }

    constexpr float c_radius = 10.0f;
    float3 new_unit_pos = float3{ cos(m_timer) * sin(m_up_timer), cos(m_up_timer), sin(m_timer) * sin(m_up_timer) };

    float4x4 look = float4x4::look_at(m_center + m_zoom * new_unit_pos, m_center, float3(0.0f, 1.0f, 0.0f));
    auto result = hlslpp::quaternion(float3x3(look.vec0, look.vec1, look.vec2));
    camera->set_view(look);
}
