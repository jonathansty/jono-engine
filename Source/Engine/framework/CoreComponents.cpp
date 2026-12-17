#include "engine.pch.h"
#include "CoreComponents.h"

#include "GameEngine.h"
#include "core/Math.h"
#include "framework/Entity.h"

namespace Framework
{

// -----------------------------------------------------------------------------
// ModelComponent
// -----------------------------------------------------------------------------

void ModelComponent::register_fields(TypeBuilder<ModelComponent>& builder)
{
    builder.field("mesh", &ModelComponent::m_model_path);
}

REGISTER_TYPE_WITH_FIELDS("/Types/Components/ModelComponent", ModelComponent, &ModelComponent::register_fields);

SERIALIZE_FN(ModelComponent)
{
    TypeManager::serialize_fields(get_static_type(), file_stream, this);
}

ModelComponent::~ModelComponent()
{
    if (m_instance)
    {
        if (GameEngine::is_created())
        {
            if (GameEngine* ge = GameEngine::instance(); ge && ge->get_render_world())
            {
                ge->get_render_world()->remove_instance(m_instance);
            }
        }
        m_instance.reset();
    }
}

void ModelComponent::on_attach(Entity* ent)
{
    Super::on_attach(ent);
    sync_render_instance();
}

void ModelComponent::on_detach(Entity* ent)
{
    if (m_instance)
    {
        if (GameEngine::is_created())
        {
            if (GameEngine* ge = GameEngine::instance(); ge && ge->get_render_world())
            {
                ge->get_render_world()->remove_instance(m_instance);
            }
        }
        m_instance.reset();
    }
    Super::on_detach(ent);
}

void ModelComponent::update(f32 dt)
{
    if (m_instance && m_parent)
    {
        m_instance->m_transform = m_parent->get_world_transform();
    }
}

void ModelComponent::set_model_path(std::string const& path)
{
    if (m_model_path == path && m_instance)
    {
        return;
    }
    m_model_path = path;
    sync_render_instance();
}

bool ModelComponent::is_loaded() const
{
    // Ask the model resource, not the instance's finalised flag: finalising is renderer-side state on the graphics thread.
    return m_instance && m_instance->m_model && m_instance->m_model->is_loaded();
}

void ModelComponent::sync_render_instance()
{
    if (!GameEngine::is_created())
    {
        return;
    }

    GameEngine* ge = GameEngine::instance();
    if (!ge || !ge->get_render_world() || !m_parent)
    {
        return;
    }

    RenderWorldRef render_world = ge->get_render_world();
    if (m_instance)
    {
        render_world->remove_instance(m_instance);
        m_instance.reset();
    }

    if (!m_model_path.empty() && ge->get_io() && ge->get_io()->exists(m_model_path.c_str()))
    {
        m_instance = render_world->create_instance(m_parent->get_world_transform(), m_model_path);
    }
}

// -----------------------------------------------------------------------------
// LightComponent
// -----------------------------------------------------------------------------

namespace
{
hlslpp::float4x4 build_light_world_transform(Framework::Entity const* parent)
{
    hlslpp::float4x4 const rot = hlslpp::float4x4(parent->get_world_rotation());
    hlslpp::float4x4 const trans = hlslpp::float4x4::translation(parent->get_world_position().xyz);
    return hlslpp::mul(rot, trans);
}
} // namespace

void LightComponent::register_fields(TypeBuilder<LightComponent>& builder)
{
    builder.field("light_type", &LightComponent::m_light_type)
        .field("color", &LightComponent::m_color)
        .field("intensity", &LightComponent::m_intensity)
        .field("range", &LightComponent::m_range)
        .field("casts_shadow", &LightComponent::m_casts_shadow);
}

REGISTER_TYPE_WITH_FIELDS("/Types/Components/LightComponent", LightComponent, &LightComponent::register_fields);

SERIALIZE_FN(LightComponent)
{
    TypeManager::serialize_fields(get_static_type(), file_stream, this);
}

LightComponent::~LightComponent()
{
    if (m_light)
    {
        if (GameEngine::is_created())
        {
            if (GameEngine* ge = GameEngine::instance(); ge && ge->get_render_world())
            {
                ge->get_render_world()->remove_light(m_light);
            }
        }
        m_light.reset();
    }
}

void LightComponent::on_attach(Entity* ent)
{
    Super::on_attach(ent);
    sync_render_light();
}

void LightComponent::on_detach(Entity* ent)
{
    if (m_light)
    {
        if (GameEngine::is_created())
        {
            if (GameEngine* ge = GameEngine::instance(); ge && ge->get_render_world())
            {
                ge->get_render_world()->remove_light(m_light);
            }
        }
        m_light.reset();
    }
    Super::on_detach(ent);
}

void LightComponent::update(f32 dt)
{
    if (!m_light || !m_parent)
    {
        return;
    }

    if (m_light->get_type() != static_cast<RenderWorldLight::LightType>(m_light_type))
    {
        sync_render_light();
        return;
    }

    m_light->set_colour(m_color * m_intensity);
    m_light->set_casts_shadow(m_casts_shadow);
    m_light->set_range(m_range);
    m_light->set_world(build_light_world_transform(m_parent));
}

void LightComponent::set_light_type(u32 type)
{
    m_light_type = type;
    sync_render_light();
}

void LightComponent::set_color(hlslpp::float3 const& color)
{
    m_color = color;
    if (m_light)
    {
        m_light->set_colour(m_color * m_intensity);
    }
}

void LightComponent::set_intensity(f32 intensity)
{
    m_intensity = intensity;
    if (m_light)
    {
        m_light->set_colour(m_color * m_intensity);
    }
}

void LightComponent::set_casts_shadow(bool casts_shadow)
{
    m_casts_shadow = casts_shadow;
    if (m_light)
    {
        m_light->set_casts_shadow(m_casts_shadow);
    }
}

void LightComponent::set_range(f32 range)
{
    m_range = range;
    if (m_light)
    {
        m_light->set_range(m_range);
    }
}

void LightComponent::sync_render_light()
{
    if (!GameEngine::is_created())
    {
        return;
    }

    GameEngine* ge = GameEngine::instance();
    if (!ge || !ge->get_render_world() || !m_parent)
    {
        return;
    }

    RenderWorldRef render_world = ge->get_render_world();
    if (m_light)
    {
        render_world->remove_light(m_light);
        m_light.reset();
    }

    auto const type = static_cast<RenderWorldLight::LightType>(m_light_type);
    m_light = render_world->create_light(type);

    if (type == RenderWorldLight::LightType::Directional)
    {
        RenderWorldCamera::CameraSettings settings{};
        settings.aspect = 1.0f;
        settings.near_clip = 0.0f;
        settings.far_clip = 25.0f;
        settings.width = 10.0f;
        settings.height = 20.0f;
        settings.projection_type = RenderWorldCamera::Projection::Orthographic;
        m_light->set_settings(settings);

        m_light->set_world(build_light_world_transform(m_parent));
    }
    else
    {
        m_light->set_range(m_range);
        m_light->set_world(build_light_world_transform(m_parent));
    }

    m_light->set_colour(m_color * m_intensity);
    m_light->set_casts_shadow(m_casts_shadow);
}

// -----------------------------------------------------------------------------
// CameraComponent
// -----------------------------------------------------------------------------

void CameraComponent::register_fields(TypeBuilder<CameraComponent>& builder)
{
    builder.field("fov", &CameraComponent::m_fov)
        .field("near_plane", &CameraComponent::m_near_plane)
        .field("far_plane", &CameraComponent::m_far_plane)
        .field("is_primary", &CameraComponent::m_is_primary);
}

REGISTER_TYPE_WITH_FIELDS("/Types/Components/CameraComponent", CameraComponent, &CameraComponent::register_fields);

SERIALIZE_FN(CameraComponent)
{
    TypeManager::serialize_fields(get_static_type(), file_stream, this);
}

void CameraComponent::on_attach(Entity* ent)
{
    Super::on_attach(ent);

    if (!GameEngine::is_created())
    {
        return;
    }

    GameEngine* ge = GameEngine::instance();
    if (!ge || !ge->get_render_world())
    {
        return;
    }

    ImVec2 const vp = ge->get_viewport_size();
    f32 const aspect = (vp.y > 0.0f) ? (vp.x / vp.y) : (16.0f / 9.0f);

    m_camera = ge->get_render_world()->create_camera();
    RenderWorldCamera::CameraSettings settings{};
    settings.aspect = aspect;
    settings.near_clip = m_near_plane;
    settings.far_clip = m_far_plane;
    settings.fov = hlslpp::radians(hlslpp::float1(m_fov));
    settings.projection_type = RenderWorldCamera::Projection::Perspective;
    m_camera->set_settings(settings);
    if (m_parent)
    {
        m_camera->set_world(m_parent->get_world_transform());
    }
}

void CameraComponent::on_detach(Entity* ent)
{
    m_camera.reset();
    Super::on_detach(ent);
}

void CameraComponent::update(f32 dt)
{
    if (m_camera && m_parent)
    {
        m_camera->set_world(m_parent->get_world_transform());
    }
}

} // namespace Framework
