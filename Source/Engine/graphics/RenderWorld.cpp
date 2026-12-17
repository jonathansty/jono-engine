#include "engine.pch.h"
#include "RenderWorld.h"

#include "GameEngine.h"
#include "core/Material.h"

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
        // The last rendered frames may still reference these instances' models
        m_pending_releases.insert(m_pending_releases.end(), m_instances.begin(), m_instances.end());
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
        // A frame that is still being rendered may point at this instance's model
        m_pending_releases.push_back(*it);
        m_instances.erase(it);
    }
}

void RenderWorld::remove_light(std::shared_ptr<RenderWorldLight> const& light)
{
    // Lights are copied into the render frame by value, so nothing needs to outlive the removal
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

void RenderWorld::take_pending_releases(std::vector<std::shared_ptr<void>>& out)
{
    std::lock_guard lock{ m_instance_cs };
    out.insert(out.end(), std::make_move_iterator(m_pending_releases.begin()), std::make_move_iterator(m_pending_releases.end()));
    m_pending_releases.clear();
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
  : RenderWorldCamera()
  , m_shadow_settings()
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
  , m_cascade(light.m_cascade)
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

RenderWorldInstance::~RenderWorldInstance()
{
}

void RenderWorldInstance::set_material_param(u32 material_index, Identifier64 const& parameter, f32 value)
{
    set_material_param(MaterialParamOverride{ float4(value, 0.0f, 0.0f, 0.0f), parameter.get_hash(), material_index, 1 });
}

void RenderWorldInstance::set_material_param(u32 material_index, Identifier64 const& parameter, float3 value)
{
    set_material_param(MaterialParamOverride{ float4(value, 0.0f), parameter.get_hash(), material_index, 3 });
}

void RenderWorldInstance::set_material_param(MaterialParamOverride const& param)
{
    auto it = std::find_if(m_material_params.begin(), m_material_params.end(), [&param](MaterialParamOverride const& existing)
        { return existing.material_index == param.material_index && existing.parameter == param.parameter; });
    if (it != m_material_params.end())
    {
        *it = param;
    }
    else
    {
        m_material_params.push_back(param);
    }
    ++m_material_params_version;
}
