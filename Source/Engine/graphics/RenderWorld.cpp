#include "engine.pch.h"
#include "RenderWorld.h"

#include "GameEngine.h"
#include "core/Material.h"

RenderWorld::RenderWorld(RenderWorld const& rhs)
{
    m_instances.reserve(rhs.m_instances.size());
    m_cameras.reserve(rhs.m_cameras.size());
    m_lights.reserve(rhs.m_lights.size());

    for (std::shared_ptr<RenderWorldInstance> const& inst : rhs.m_instances)
    {
        m_instances.push_back(std::make_shared<RenderWorldInstance>(*inst));
    }

    for (std::shared_ptr<RenderWorldCamera> const& cam : rhs.m_cameras)
    {
        m_cameras.push_back(std::make_shared<RenderWorldCamera>(*cam));
    }

    for (std::shared_ptr<RenderWorldLight> const& light : rhs.m_lights)
    {
        m_lights.push_back(std::make_shared<RenderWorldLight>(*light));
    }

    m_active_camera = rhs.m_active_camera;
}

RenderWorld& RenderWorld::operator=(RenderWorld const& rhs)
{
    m_instances.reserve(rhs.m_instances.size());
    m_cameras.reserve(rhs.m_cameras.size());
    m_lights.reserve(rhs.m_lights.size());

    m_instances.clear();
    m_cameras.clear();
    m_lights.clear();

    for (std::shared_ptr<RenderWorldInstance> const& inst : rhs.m_instances)
    {
        m_instances.push_back(std::make_shared<RenderWorldInstance>(*inst));
    }

    for (std::shared_ptr<RenderWorldCamera> const& cam : rhs.m_cameras)
    {
        m_cameras.push_back(std::make_shared<RenderWorldCamera>(*cam));
    }

    for (std::shared_ptr<RenderWorldLight> const& light : rhs.m_lights)
    {
        m_lights.push_back(std::make_shared<RenderWorldLight>(*light));
    }

    m_active_camera = rhs.m_active_camera;
    return *this;
}

void RenderWorld::init()
{
    m_instances.reserve(c_instance_reserve);
    m_cameras.reserve(c_camera_reserve);
    m_lights.reserve(c_light_reserve);
}

void RenderWorld::clear()
{
    {
        std::lock_guard lock{ m_instance_cs };
        m_instances.clear();
    }
    {
        std::lock_guard lock{ m_camera_cs };
        m_cameras.clear();
        m_active_camera = 0;
    }
    {
        std::lock_guard lock{ m_lights_cs };
        m_lights.clear();
    }
}

std::shared_ptr<RenderWorldInstance> RenderWorld::create_instance(float4x4 transform, std::string const& mesh)
{
    std::lock_guard lock{ m_instance_cs };
    std::shared_ptr<RenderWorldInstance> inst = std::make_shared<RenderWorldInstance>(transform);

    ModelHandle::init_parameters params{};
    params.path = mesh;
    inst->m_model = ResourceLoader::instance()->load<ModelHandle>(params, false, false);
    inst->m_object_id = m_next_object_id++;

    m_instances.push_back(inst);

    return inst;
}

std::shared_ptr<RenderWorldCamera> RenderWorld::create_camera()
{
    std::lock_guard lock{ m_camera_cs };
    auto cam = std::make_shared<RenderWorldCamera>();
    m_cameras.push_back(cam);
    return cam;
}

std::shared_ptr<RenderWorldLight> RenderWorld::create_light(RenderWorldLight::LightType type)
{
    std::lock_guard lock{ m_lights_cs };
    auto result = std::make_shared<RenderWorldLight>(type);
    m_lights.push_back(result);
    return result;
}

void RenderWorld::remove_instance(std::shared_ptr<RenderWorldInstance> const& instance)
{
    std::lock_guard lock{ m_instance_cs };
    auto it = std::find(m_instances.begin(), m_instances.end(), instance);
    if (it != m_instances.end())
    {
        m_instances.erase(it);
    }
}

void RenderWorld::remove_light(std::shared_ptr<RenderWorldLight> const& light)
{
    std::lock_guard lock{ m_lights_cs };
    auto it = std::find(m_lights.begin(), m_lights.end(), light);
    if (it != m_lights.end())
    {
        m_lights.erase(it);
    }
}

std::shared_ptr<RenderWorldCamera> RenderWorld::get_view_camera() const
{
    if (m_active_camera < m_cameras.size())
    {
        return m_cameras[m_active_camera];
    }
    return nullptr;
}

RenderWorldCamera::RenderWorldCamera()
  : m_view()
  , m_world()
  , m_dirty(true)
  , m_settings()
  , m_proj()
{
}

RenderWorldCamera::RenderWorldCamera(RenderWorldCamera const& rhs)
  : m_view(rhs.m_view)
  , m_world(rhs.m_world)
  , m_dirty(true)
  , m_settings(rhs.m_settings)
  , m_proj(rhs.m_proj)
{
}

RenderWorldCamera::~RenderWorldCamera()
{
}

void RenderWorldCamera::set_aspect(f32 aspect)
{
    m_settings.aspect = aspect;
    m_dirty = true;
}

void RenderWorldCamera::update() const
{
    if (m_dirty)
    {
        bool reverse_z = m_settings.reverse_z;
        f32 near_clip = m_settings.near_clip;
        f32 far_clip = m_settings.far_clip;

        if (m_settings.projection_type == Projection::Perspective)
        {
            hlslpp::projection proj(hlslpp::frustum::field_of_view_y(m_settings.fov, m_settings.aspect, near_clip, far_clip), reverse_z ? hlslpp::zclip::minus_one : hlslpp::zclip::zero);
            m_proj = float4x4::perspective(proj);
        }
        else if (m_settings.projection_type == Projection::Orthographic)
        {
            hlslpp::projection proj(hlslpp::frustum(m_settings.width, m_settings.height, near_clip, far_clip), reverse_z ? hlslpp::zclip::minus_one : hlslpp::zclip::zero);
            m_proj = float4x4::orthographic(proj);
        }

        m_vp = hlslpp::mul(m_view, m_proj);

        m_dirty = false;
    }
}

RenderWorldLight::RenderWorldLight(LightType type)
  : m_shadow_settings()
  , m_cascade()
  , m_type(type)
  , m_colour(1.0f, 1.0f, 1.0f)
  , m_range(10.0f)
  , m_cone_angle(hlslpp::radians((float1)30.0f))
  , m_outer_cone_angle(hlslpp::radians((float1)30.0f))
{
}

RenderWorldLight::RenderWorldLight(RenderWorldLight const& light)
  : RenderWorldCamera(light)
  , m_shadow_settings(light.m_shadow_settings)
  , m_type(light.m_type)
  , m_colour(light.m_colour)
  , m_range(light.m_range)
  , m_cone_angle(light.m_cone_angle)
  , m_outer_cone_angle(light.m_outer_cone_angle)
{
}

RenderWorldInstance::RenderWorldInstance(float4x4 const& transform)
  : m_transform(transform)
{
}

RenderWorldInstance::RenderWorldInstance(RenderWorldInstance const& rhs)
  : m_finalised(rhs.m_finalised)
  , m_transform(rhs.m_transform)
  , m_object_id(rhs.m_object_id)
  , m_model(rhs.m_model)
  , m_material_overrides(rhs.m_material_overrides)
{
}

RenderWorldInstance::~RenderWorldInstance()
{
}

bool RenderWorldInstance::is_ready() const
{
    return m_finalised;
}

void RenderWorldInstance::finalise()
{
    ASSERT(m_model->is_loaded());
    if (!m_finalised)
    {
        Model const* res = m_model->get();
        m_material_overrides.resize(res->get_material_count());

        for (u32 i = 0; i < res->get_material_count(); ++i)
        {
            if (m_material_overrides[i])
            {
                m_material_overrides[i]->bind(res->get_material(i));
            }
        }

        m_finalised = true;
    }
}

void RenderWorldInstance::update()
{
    Model const* res = m_model ? m_model->get() : nullptr;
    if (!res)
    {
        return;
    }

    if (!m_model->is_loaded())
    {
        return;
    }

    for (u32 i = 0; i < res->get_material_count(); ++i)
    {
        get_material_instance(i)->update();
    }
}

void RenderWorldInstance::set_dynamic_material(u32 idx, std::shared_ptr<MaterialInstance> instance)
{
    m_material_overrides.resize(idx + 1);
    m_material_overrides[idx] = instance;
}

MaterialInstance const* RenderWorldInstance::get_material_instance(u32 idx) const
{
    if (m_material_overrides[idx])
    {
        return m_material_overrides[idx].get();
    }

    return m_model->get()->get_material(idx);
}

MaterialInstance* RenderWorldInstance::get_material_instance(u32 idx)
{
    if (idx < m_material_overrides.size() && m_material_overrides[idx])
    {
        return m_material_overrides[idx].get();
    }

    return m_model->get()->get_material(idx);
}

VertexLayoutFlags RenderWorldInstance::get_element_usages(u32 idx) const
{
    return m_model->get()->get_element_usages(idx);
}
