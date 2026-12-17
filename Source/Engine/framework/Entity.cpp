#include "engine.pch.h"
#include "Entity.h"

#include "Component.h"
#include "core/Math.h"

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

    // Row vectors: scale first, then rotate, then translate (v * S * R * T).
    return hlslpp::mul(scale_mat, hlslpp::mul(rot_mat, trans_mat));
}

hlslpp::float4 Entity::get_world_position() const
{
    // The translation is the last row of the world matrix (row-vector convention).
    float4x4 const world = get_world_transform();
    return hlslpp::float4(world.f32_128_3[0], world.f32_128_3[1], world.f32_128_3[2], 1.0f);
}

hlslpp::quaternion Entity::get_world_rotation() const
{
    // hlslpp's mul(q1, q2) is the Hamilton product q1 * q2, which applies q2 first.
    // The local rotation is applied before the parent's, so it goes on the right.
    if (m_parent)
    {
        return hlslpp::normalize(hlslpp::mul(m_parent->get_world_rotation(), m_rot));
    }
    return m_rot;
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

void Entity::add_component(Component* component)
{
    m_components.push_back(component);
}

} // namespace Framework
