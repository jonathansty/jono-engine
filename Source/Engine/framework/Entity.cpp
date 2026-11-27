#include "engine.pch.h"
#include "Entity.h"

#include "Component.h"
#include "core/Math.h"

#ifdef ENABLE_RTTR
#include <rttr/registration>

RTTR_REGISTRATION
{
    using namespace rttr;
    using namespace Framework;

    registration::class_<Entity>("Entity")(Versioning::version(1))
        .property("name", &Entity::m_name)
        .property("position", &Entity::get_pos, &Entity::set_pos)
        .property("rotation", &Entity::get_rot_euler, &Entity::set_rot_euler)
        .property("scale", &Entity::get_scale, &Entity::set_scale);
}
#endif

using hlslpp::float3;
using hlslpp::float4;
using hlslpp::float4x4;
using hlslpp::quaternion;

namespace Framework
{

Entity::Entity(float3 pos)
  : m_pos(pos.x, pos.y, pos.z, 1.0f)
{
}

Entity::Entity()
  : Entity(float2{ 0.0f, 0.0f })
{
}

Entity::Entity(float2 pos)
  : Entity({ pos.x, pos.y, 0.0f })
{
}

void Entity::set_local_position(float4 pos)
{
    m_pos = pos;
}

void Entity::set_local_position(float3 pos)
{
    m_pos = float4(pos, 1.0f);
}

void Entity::set_local_scale(float3 scale)
{
    m_scale = scale;
}

void Entity::set_rotation(hlslpp::quaternion quat)
{
    m_rot = quat;
}

void Entity::set_rotation(f32 angle)
{
    set_rotation(quaternion::rotation_euler_zxy({ 0.0f, 0.0f, angle }));
}

float4x4 Entity::get_world_transform() const
{
    float4x4 curr = get_local_transform();
    if (m_parent)
    {
        curr = hlslpp::mul(curr, m_parent->get_world_transform());
    }

    return curr;
}

float4x4 Entity::get_local_transform() const
{
    float4x4 trans_mat = float4x4::translation(m_pos.xyz);
    float4x4 rot_mat = float4x4(m_rot);
    float4x4 scale_mat = float4x4::scale(m_scale.x, m_scale.y, m_scale.z);

    return hlslpp::mul(rot_mat, hlslpp::mul(scale_mat, trans_mat));
}

hlslpp::float4 Entity::get_world_position() const
{
    float4x4 world = get_world_transform();
    return hlslpp::mul(world, hlslpp::float4(m_pos));
}

Entity::~Entity()
{
    for (auto comp : m_components)
    {
        comp->on_detach(this);
        delete comp;
    }
    m_components.clear();
}

void Entity::update(f32 dt)
{
    for (Component* el : m_components)
    {
        if (el->is_active())
        {
            el->update(dt);
        }
    }
}

void Entity::set_local_position(float2 pos)
{
    m_pos = { pos.x, pos.y, 0.0f, 1.0f };
}

void Entity::set_local_position(f32 x, f32 y)
{
    set_local_position(float2{ x, y });
}

float4 Entity::get_local_position() const
{
    return m_pos;
}

#ifdef ENABLE_RTTR
Component* Entity::create_component(rttr::type const& t)
{
    assert(t.is_derived_from(rttr::type::get<Component>()));
    rttr::variant obj = t.create();
    if (obj.can_convert<Component*>())
    {
        obj.convert<Component*>();
    }
    Component* comp = obj.get_value<Component*>();
    m_components.push_back(comp);

    comp->on_attach(this);

    return comp;
}
#endif

void Entity::add_component(Component* component)
{
    m_components.push_back(component);
}

#ifdef ENABLE_RTTR
Component* Entity::get_component(rttr::type const& t) const
{
    for (Component* c : m_components)
    {
        rttr::type info = rttr::type::get(*c);
        if (info == t)
        {
            return c;
        }
    }

    return nullptr;
}
#endif

} // namespace Framework
