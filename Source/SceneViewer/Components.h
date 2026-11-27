#pragma once

#include "framework/framework.h"

#include "graphics/2DRenderContext.h"

class ModelHandle;

using hlslpp::float3;
using hlslpp::float4;
using hlslpp::float4x4;
using hlslpp::quaternion;

class SimpleMovement2D final : public Framework::Component
{
    // RTTR_ENABLE(Framework::Component);

public:
    SimpleMovement2D();

    SimpleMovement2D(float2 pos, float speed);

    ~SimpleMovement2D() override;

    void on_attach(Framework::Entity* ent) override;
    void update(f32 dt) override;

    void set_speed(float speed) { m_speed = speed; }

    void reset() { m_speed = 0.0; }

    float4 m_offset;
    float m_elapsed = 0.0;
    float m_speed;
};

class SimpleMovement3D final : public Framework::Component
{
    // RTTR_ENABLE(Framework::Component);

public:
    SimpleMovement3D() = default;

    ~SimpleMovement3D() override = default;

    void update(f32 dt) override
    {
        m_elapsed += dt * m_speed;
        Framework::Entity* ent = get_entity();
        float3 up{ 0.0f, 1.0f, 0.0f };

        quaternion rot = ent->get_rotation();
        quaternion added = quaternion::rotation_axis(up, hlslpp::radians(hlslpp::float1(dt * m_speed)));
        rot = hlslpp::mul(rot, added);
        ent->set_rotation(rot);
        // ent->set_local_position(m_offset.x + cos(m_elapsed) * 100.0, m_offset.y + sin(m_elapsed) * 100.0);
    }

    void set_speed(float speed) { m_speed = speed; }

    float m_elapsed = 0.0f;
    float m_speed = 0.0f;
};

#if FEATURE_D2D
class BitmapComponent final : public Framework::Component
{
    // RTTR_ENABLE(Framework::Component);

public:
    BitmapComponent()
      : Component()
    {
    }

    BitmapComponent(std::string const& path)
      : Framework::Component()
    {
        m_bmp = Bitmap::load(path);
    }
    ~BitmapComponent() override
    {
    }

    void render() override
    {
        // GameEngine::instance()->_d2d_ctx->draw_bitmap(m_bmp.get(), (int)(-m_bmp->get_width() / 2.0), (int)(-m_bmp->get_height() / 2.0));
    }

    std::unique_ptr<Bitmap> m_bmp;
};
#endif

class ModelComponent final : public Framework::Component
{
    // RTTR_ENABLE(Framework::Component);

public:
    using Entity = Framework::Entity;

    ModelComponent();
    ~ModelComponent() override;

    void on_attach(Entity* ent) override;
    void on_detach(Entity* ent) override;

    bool is_loaded() const;
    void set_model_path(std::string const& mesh);

    std::string const& get_model_path();

private:
    std::string m_model_path;

    RenderWorldInstanceRef m_instance;
};

class LightComponent final : public Framework::Component
{
    // RTTR_ENABLE(Framework::Component);
    // RTTR_REGISTRATION_FRIEND;

public:
    using Entity = Framework::Entity;

    LightComponent()
      : m_color({ float3(0.0, 0.0, 0.0) })
      , m_intensity(0.0)
    {
    }

    ~LightComponent() override {}

    hlslpp::float3 get_color() { return m_color; }

private:
    Helpers::WrapperFloat3 m_color;
    float m_intensity;
};

class CameraComponent final : public Framework::Component
{
    // RTTR_ENABLE(Framework::Component);
    // RTTR_REGISTRATION_FRIEND;

public:
    using Entity = Framework::Entity;

    CameraComponent();
    ~CameraComponent() override;

    CameraComponent& operator=(CameraComponent const&) = delete;

    void update(f32 dt) override;

    void look_at(float3 eye, float3 target, float3 up = { 0.0, 0.0f, 1.0f });

    float get_fov() const { return m_fov; }
    float get_near_plane() const { return m_near_plane; }
    float get_far_plane() const { return m_far_plane; }

    float set_fov(float fov)
    {
        assert(fov > 0.01f && fov < 180.0f);
        m_fov = fov;
    }

    float set_planes(float n, float f)
    {
        m_near_plane = n;
        m_far_plane = f;
    }

    static const float c_default_fov;

private:
    float m_fly_speed;
    float m_fov;
    float m_near_plane;
    float m_far_plane;

    float m_x_angle;
    float m_y_angle;

    hlslpp::float2 m_prev_position;
};
