#include "SceneViewer.pch.h"
#include "Components.h"

#include "Core/TextureResource.h"
#include "Core/ModelResource.h"
#include "Core/MaterialResource.h"
#include "Core/Material.h"

#include "Engine/InputManager.h"

// RTTR_REGISTRATION{
//	using namespace rttr;
//
//	registration::class_<SimpleMovement2D>("SimpleMovement2D")(Versioning::version(2))
//		.constructor()(rttr::policy::ctor::as_raw_ptr);
//
//	registration::class_<SimpleMovement3D>("SimpleMovement3D")(Versioning::version(2))
//		.constructor()(rttr::policy::ctor::as_raw_ptr)
//		.property("Speed", &SimpleMovement3D::m_speed)
//		.property("Elapsed", &SimpleMovement3D::m_elapsed)
//		;
//
//	#if FEATURE_D2D
//	registration::class_<BitmapComponent>("BitmapComponent")(Versioning::version(2))
//		.constructor()(rttr::policy::ctor::as_raw_ptr);
//	#endif
//
//	registration::class_<CameraComponent>("CameraComponent")(Versioning::version(2))
//		.constructor()(rttr::policy::ctor::as_raw_ptr)
//		.property("FoV", &CameraComponent::m_fov);
//
//	registration::class_<LightComponent>("LightComponent")(Versioning::version(2))
//		.constructor()(rttr::policy::ctor::as_raw_ptr)
//		.property("Intensity", &LightComponent::m_intensity)
//		.property("Color", &LightComponent::m_color);
//
//	registration::class_<ModelComponent>("SimpleMeshComponent")(Versioning::version(2))
//		.constructor()(rttr::policy::ctor::as_raw_ptr)
//		.property("ModelPath", &ModelComponent::get_model_path, &ModelComponent::set_model_path);
// }

SimpleMovement2D::SimpleMovement2D(float2 pos, float speed)
  : Component()
  , m_speed(speed)
  , m_elapsed(0.0)
  , m_offset(float4{ pos.x, pos.y, 0.0f, 1.0f })
{
}

SimpleMovement2D::SimpleMovement2D()
  : Component()
  , m_speed(0.0)
  , m_elapsed(0.0)
  , m_offset(float4{ 0.0f, 0.0f, 0.0f, 1.0f })
{
}

SimpleMovement2D::~SimpleMovement2D()
{
}

void SimpleMovement2D::on_attach(Framework::Entity* ent)
{
    __super::on_attach(ent);

    m_offset = ent->get_local_position();
}

void SimpleMovement2D::update(f32 dt)
{
    m_elapsed += dt * m_speed;
    Framework::Entity* ent = get_entity();
    float3 up{ 0.0f, 0.0f, 1.0f };

    quaternion rot = ent->get_rotation();
    quaternion added = quaternion::rotation_axis(up, hlslpp::radians(hlslpp::float1(dt * m_speed)));
    // rot = hlslpp::mul(rot, added);
    rot = hlslpp::mul(rot, added);
    ent->set_rotation(rot);
    // ent->set_local_position(m_offset.x + cos(m_elapsed) * 100.0, m_offset.y + sin(m_elapsed) * 100.0);
}

ModelComponent::ModelComponent()
{
}

ModelComponent::~ModelComponent()
{
}

void ModelComponent::on_attach(Entity* ent)
{
    __super::on_attach(ent);

    RenderWorldRef render_world = GameEngine::instance()->get_render_world();
    m_instance = render_world->create_instance(ent->get_world_transform(), get_model_path());
}

void ModelComponent::on_detach(Entity* ent)
{
    __super::on_detach(ent);

    RenderWorldRef render_world = GameEngine::instance()->get_render_world();
    render_world->remove_instance(m_instance);
}

bool ModelComponent::is_loaded() const
{
    return m_instance->is_ready();
}

void ModelComponent::set_model_path(std::string const& mesh)
{
    m_model_path = mesh;
}

std::string const& ModelComponent::get_model_path()
{
    return m_model_path;
}

const float CameraComponent::c_default_fov = 45.0f;

CameraComponent::CameraComponent()
  : Framework::Component()
  , m_fov(c_default_fov)
  , m_near_plane(0.5f)
  , m_far_plane(1200.0f)
  , m_prev_position(float2{ 0.0, 0.0 })
  , m_x_angle(0.0f)
  , m_y_angle(0.0f)
  , m_fly_speed(16.0f)
{
}

CameraComponent::~CameraComponent()
{
}

void CameraComponent::look_at(float3 eye, float3 target, float3 up /*= { 0.0,0.0f,1.0f }*/)
{
    // forward
    float3 t_forward = hlslpp::normalize(target - eye);
    float3 t_right = hlslpp::cross(t_forward, up);
    float3 t_up = hlslpp::cross(t_right, t_forward);

    float4x4 matrix = hlslpp::float4x4(float4(t_right, 0.0f), float4(t_up, 0.0f), float4(t_right, 0.0f), float4(0.0f));

    this->get_entity()->set_local_position(eye);

    quaternion quat = quaternion::rotation_euler_zxy(float3{ 0.0f, 0.0f, 0.0f });
    this->get_entity()->set_rotation(quat);
    // XMVECTOR quat = XMQuaternionRotationMatrix(XMLoadFloat4x4(&matrix));
    // this->get_entity()->set_rotation(quat);
}

void CameraComponent::update(f32 dt)
{
    // Ignore any input if ImGui is focused
    InputManager* input = get_global_context()->m_input_manager;

    bool skip = GameEngine::instance()->want_capture_mouse() || GameEngine::instance()->want_capture_keyboard();
    if (skip || !GameEngine::instance()->is_viewport_focused() || !input->is_mouse_button_down(VK_LBUTTON))
    {
        m_prev_position = GameEngine::instance()->get_mouse_pos_in_viewport();
        return;
    }

    if (input->is_key_pressed(KeyCode::R))
    {
        get_entity()->set_local_position(float3{ 0, 0, 0 });
        get_entity()->set_rotation(quaternion::identity());
        return;
    }

    float4 right = { 1.0f, 0.0f, 0.0f, 0.0f };
    float4 up = { 0.0f, 1.0f, 0.0f, 0.0f };
    float4 forward = { 0.0f, 0.0f, 1.0f, 0.0f };

    float4x4 world = get_entity()->get_local_transform();

    // Update forward to be the world forward
    forward = hlslpp::mul(forward, world);
    right = hlslpp::mul(right, world);

    Entity* ent = get_entity();
    float4 movement = float4(0.0f);
    float fly_speed = m_fly_speed;

    if (input->is_key_down(KeyCode::LShift))
    {
        fly_speed *= 1.5f;
    }

    if (input->is_key_down(KeyCode::W))
    {
        movement += movement + forward * fly_speed * dt;
    }

    if (input->is_key_down(KeyCode::S))
    {
        movement += movement + forward * -fly_speed * dt;
    }

    if (input->is_key_down(KeyCode::D))
    {
        movement += right * -fly_speed * dt;
    }

    if (input->is_key_down(KeyCode::A))
    {
        movement += right * fly_speed * dt;
    }

    if (input->is_key_down(KeyCode::Space))
    {
        movement += up * (fly_speed * 0.5f) * dt;
    }

    if (input->is_key_down(KeyCode::LControl))
    {
        movement -= up * (fly_speed * 0.5f) * dt;
    }

    float4 pos = ent->get_local_position();
    pos += movement;
    ent->set_local_position(pos);

    // Handle rotation
    {
        float2 current = GameEngine::instance()->get_mouse_pos_in_viewport();
        double x = current.x - m_prev_position.x;
        double y = current.y - m_prev_position.y;
        m_prev_position = current;

        m_x_angle -= (float)x;
        m_y_angle -= (float)y;
        // Do stuff

        float x_angle = hlslpp::radians(hlslpp::float1(4.9f)) * dt * m_x_angle;
        float y_angle = hlslpp::radians(hlslpp::float1(4.9f)) * dt * m_y_angle;

        quaternion x_quat = quaternion::rotation_axis(up.xyz, x_angle);

        // recalculate our right vector for the new position
        right = float4(hlslpp::mul(x_quat, right.xyz), 0.0);
        quaternion y_quat = quaternion::rotation_axis(right.xyz, y_angle);
        quaternion transform_result = hlslpp::mul(y_quat, x_quat);
        ent->set_rotation(transform_result);
    }
}
