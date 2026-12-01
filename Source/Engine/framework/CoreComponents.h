#pragma once

#include "framework/Component.h"
#include "graphics/RenderWorld.h"

#include <string>

namespace Framework
{

class ENGINE_API ModelComponent final : public Component
{
    CLASS(ModelComponent, Component)

public:
    ModelComponent() = default;
    ~ModelComponent() override;

    void on_attach(Entity* ent) override;
    void on_detach(Entity* ent) override;
    void update(f32 dt) override;

    void set_model_path(std::string const& path);
    std::string const& get_model_path() const { return m_model_path; }

    bool is_loaded() const;
    RenderWorldInstanceRef const& get_render_instance() const { return m_instance; }

    static void register_fields(TypeBuilder<ModelComponent>& builder);

private:
    void sync_render_instance();

    std::string m_model_path;
    RenderWorldInstanceRef m_instance;
};

class ENGINE_API LightComponent final : public Component
{
    CLASS(LightComponent, Component)

public:
    LightComponent() = default;
    ~LightComponent() override;

    void on_attach(Entity* ent) override;
    void on_detach(Entity* ent) override;
    void update(f32 dt) override;

    void set_light_type(u32 type);
    u32 get_light_type() const { return m_light_type; }

    void set_color(hlslpp::float3 const& color);
    hlslpp::float3 const& get_color() const { return m_color; }

    void set_intensity(f32 intensity);
    f32 get_intensity() const { return m_intensity; }

    void set_casts_shadow(bool casts_shadow);
    bool get_casts_shadow() const { return m_casts_shadow; }

    void set_range(f32 range);
    f32 get_range() const { return m_range; }

    RenderWorldLightRef const& get_render_light() const { return m_light; }

    static void register_fields(TypeBuilder<LightComponent>& builder);

private:
    void sync_render_light();

    // Matches RenderWorldLight::LightType (0 = Directional, 1 = Point, 2 = Spot)
    u32 m_light_type = 0;
    hlslpp::float3 m_color = hlslpp::float3(1.0f, 1.0f, 1.0f);
    f32 m_intensity = 1.0f;
    f32 m_range = 10.0f;
    bool m_casts_shadow = true;

    RenderWorldLightRef m_light;
};

class ENGINE_API CameraComponent final : public Component
{
    CLASS(CameraComponent, Component)

public:
    CameraComponent() = default;
    ~CameraComponent() override = default;

    void on_attach(Entity* ent) override;
    void on_detach(Entity* ent) override;
    void update(f32 dt) override;

    f32 get_fov() const { return m_fov; }
    void set_fov(f32 fov) { m_fov = fov; }

    f32 get_near_plane() const { return m_near_plane; }
    void set_near_plane(f32 near_plane) { m_near_plane = near_plane; }

    f32 get_far_plane() const { return m_far_plane; }
    void set_far_plane(f32 far_plane) { m_far_plane = far_plane; }

    bool is_primary() const { return m_is_primary; }
    void set_primary(bool primary) { m_is_primary = primary; }

    RenderWorldCameraRef const& get_render_camera() const { return m_camera; }

    static void register_fields(TypeBuilder<CameraComponent>& builder);

private:
    f32 m_fov = 45.0f;
    f32 m_near_plane = 0.5f;
    f32 m_far_plane = 250.0f;
    bool m_is_primary = false;

    RenderWorldCameraRef m_camera;
};

} // namespace Framework
