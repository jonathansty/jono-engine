#include "sceneviewer.pch.h"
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

void SimpleMovement2D::OnAttach(framework::Entity* ent)
{
    __super::OnAttach(ent);

    m_offset = ent->GetLocalPosition();
}

void SimpleMovement2D::Update(float dt)
{
    m_elapsed += dt * m_speed;
    framework::Entity* ent = GetEntity();
    float3 up{ 0.0f, 0.0f, 1.0f };

    quaternion rot = ent->GetRotation();
    quaternion added = quaternion::rotation_axis(up, hlslpp::radians(hlslpp::float1(dt * m_speed)));
    // rot = hlslpp::mul(rot, added);
    rot = hlslpp::mul(rot, added);
    ent->SetRotation(rot);
    // ent->SetLocalPosition(m_offset.x + cos(m_elapsed) * 100.0, m_offset.y + sin(m_elapsed) * 100.0);
}

ModelComponent::ModelComponent()
{
}

ModelComponent::~ModelComponent()
{
}

void ModelComponent::OnAttach(Entity* ent)
{
    __super::OnAttach(ent);

    RenderWorldRef render_world = GameEngine::instance()->get_render_world();
    m_instance = render_world->create_instance(ent->GetWorldTransform(), get_model_path());
}

void ModelComponent::OnDetach(Entity* ent)
{
    __super::OnDetach(ent);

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
  : framework::Component()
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

    this->GetEntity()->SetLocalPosition(eye);

    quaternion quat = quaternion::rotation_euler_zxy(float3{ 0.0f, 0.0f, 0.0f });
    this->GetEntity()->SetRotation(quat);
    // XMVECTOR quat = XMQuaternionRotationMatrix(XMLoadFloat4x4(&matrix));
    // this->GetEntity()->SetRotation(quat);
}

void CameraComponent::Update(float dt)
{
    // Ignore any input if ImGui is focused
    InputManager* input = get_global_context()->m_input_manager;

    bool skip = GameEngine::instance()->WantCaptureMouse() || GameEngine::instance()->WantCaptureKeyboard();
    if (skip || !GameEngine::instance()->IsViewportFocused() || !input->IsMouseButtonDown(VK_LBUTTON))
    {
        m_prev_position = GameEngine::instance()->GetMousePosInViewport();
        return;
    }

    if (input->IsKeyPressed(KeyCode::R))
    {
        GetEntity()->SetLocalPosition(float3{ 0, 0, 0 });
        GetEntity()->SetRotation(quaternion::identity());
        return;
    }

    float4 right = { 1.0f, 0.0f, 0.0f, 0.0f };
    float4 up = { 0.0f, 1.0f, 0.0f, 0.0f };
    float4 forward = { 0.0f, 0.0f, 1.0f, 0.0f };

    float4x4 world = GetEntity()->GetLocalTransform();

    // Update forward to be the world forward
    forward = hlslpp::mul(forward, world);
    right = hlslpp::mul(right, world);

    Entity* ent = GetEntity();
    float4 movement = float4(0.0f);
    float fly_speed = m_fly_speed;

    if (input->IsKeyDown(KeyCode::LShift))
    {
        fly_speed *= 1.5f;
    }

    if (input->IsKeyDown(KeyCode::W))
    {
        movement += movement + forward * fly_speed * dt;
    }

    if (input->IsKeyDown(KeyCode::S))
    {
        movement += movement + forward * -fly_speed * dt;
    }

    if (input->IsKeyDown(KeyCode::D))
    {
        movement += right * -fly_speed * dt;
    }

    if (input->IsKeyDown(KeyCode::A))
    {
        movement += right * fly_speed * dt;
    }

    if (input->IsKeyDown(KeyCode::Space))
    {
        movement += up * (fly_speed * 0.5f) * dt;
    }

    if (input->IsKeyDown(KeyCode::LControl))
    {
        movement -= up * (fly_speed * 0.5f) * dt;
    }

    float4 pos = ent->GetLocalPosition();
    pos += movement;
    ent->SetLocalPosition(pos);

    // Handle rotation
    {
        float2 current = GameEngine::instance()->GetMousePosInViewport();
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
        ent->SetRotation(transform_result);
    }
}
