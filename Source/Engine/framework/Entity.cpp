#include "engine.pch.h"
#include "Entity.h"

#include "Component.h"
#include "core/Math.h"

#ifdef ENABLE_RTTR
#include <rttr/registration>

RTTR_REGISTRATION
{
    using namespace rttr;
    using namespace framework;

    registration::class_<Entity>("Entity")(Versioning::version(1))
        .property("name", &Entity::m_Name)
        .property("position", &Entity::GetPos, &Entity::SetPos)
        .property("rotation", &Entity::GetRotEuler, &Entity::SetRotEuler)
        .property("scale", &Entity::GetScale, &Entity::SetScale);
}
#endif

using hlslpp::float1;
using hlslpp::float3;
using hlslpp::float4;
using hlslpp::float4x4;
using hlslpp::quaternion;

namespace framework
{

Entity::Entity(float3 pos)
  : m_Parent()
  , m_Pos(pos.x, pos.y, pos.z, 1.0f)
  , m_Scale(float3{ 1.0f, 1.0f, 1.0f })
  , m_Rot(hlslpp::quaternion::identity())
  , m_Id()
{
}

Entity::Entity()
  : Entity(float2{ 0.0f, 0.0f })
{
}

Entity::Entity(float2 pos)
  : Entity({ pos.x, pos.y, 0.0 })
{
}

void Entity::SetLocalPosition(float4 pos)
{
    m_Pos = pos;
}
void Entity::SetLocalPosition(float3 pos)
{
    m_Pos = float4(pos, 1.0f);
}

void Entity::SetLocalScale(float3 scale)
{
    m_Scale = scale;
}

void Entity::SetRotation(hlslpp::quaternion quat)
{
    m_Rot = quat;
}

using hlslpp::float3;
using hlslpp::float4x4;

void Entity::SetRotation(float angle)
{
    SetRotation(quaternion::rotation_euler_zxy({ 0.0, 0.0, angle }));
}

float4x4 Entity::GetWorldTransform() const
{
    float4x4 curr = GetLocalTransform();
    if (m_Parent)
    {
        curr = hlslpp::mul(curr, m_Parent->GetWorldTransform());
    }

    return curr;
}

float4x4 Entity::GetLocalTransform() const
{
    float4x4 m = float4x4::identity();

    float4 pos = m_Pos;
    float4x4 transMat = float4x4::translation(pos.xyz);
    float4x4 rotMat = float4x4(m_Rot);
    float4x4 scaleMat = float4x4::scale(m_Scale.x, m_Scale.y, m_Scale.z);

    return hlslpp::mul(rotMat, hlslpp::mul(scaleMat, transMat));
}

hlslpp::float4 Entity::GetWorldPosition() const
{
    float4x4 world = GetWorldTransform();
    return hlslpp::mul(world, hlslpp::float4(m_Pos));
}

Entity::~Entity()
{
    for (auto comp : m_Components)
    {
        comp->OnDetach(this);
        delete comp;
    }
    m_Components.clear();
}

void Entity::Update(float dt)
{
    for (Component* el : m_Components)
    {
        if (el->IsActive())
        {
            el->Update(dt);
        }
    }
}

void Entity::SetLocalPosition(float2 pos)
{
    m_Pos = { pos.x, pos.y, 0.0, 1.0f };
}

void Entity::SetLocalPosition(float x, float y)
{
    SetLocalPosition(float2{ x, y });
}

float4 Entity::GetLocalPosition() const
{
    return m_Pos;
}

#ifdef ENABLE_RTTR
framework::Component* Entity::CreateComponent(rttr::type const& t)
{
    assert(t.is_derived_from(rttr::type::get<Component>()));
    rttr::variant obj = t.create();
    if (obj.can_convert<Component*>())
    {
        obj.convert<Component*>();
    }
    Component* comp = obj.get_value<Component*>();
    m_Components.push_back(comp);

    comp->OnAttach(this);

    return comp;
}
#endif

void Entity::AddComponent(Component* component)
{
    m_Components.push_back(component);
}

#ifdef ENABLE_RTTR
Component* Entity::GetComponent(rttr::type const& t) const
{
    for (Component* c : m_Components)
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

} // namespace framework
