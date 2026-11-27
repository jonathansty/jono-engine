#pragma once

#include "core/Types.h"

#include "framework/World.h"

#ifdef ENABLE_RTTR
// Component versioning helper
#include <rttr/registration>
struct Versioning
{
    static rttr::detail::metadata version(uint32_t id)
    {
        return rttr::detail::metadata(Versioning::get_key(), id);
    }

    static const char* get_key() { return "version"; }
};
#endif

namespace framework
{

class EntityDebugOverlay;
class Component;

class ENGINE_API Entity
{
#ifdef ENABLE_RTTR
    RTTR_REGISTRATION_FRIEND;
#endif
    friend class World;

public:
    Entity();
    explicit Entity(float2 pos);
    explicit Entity(float3 pos);

    virtual ~Entity();

    // Helper to update the entire entities and it's component
    // #TODO: This should be managed by systems instead
    virtual void Update(float dt);

// Create a component from a type
#ifdef ENABLE_RTTR
    Component* CreateComponent(rttr::type const& t);

    Component* GetComponent(rttr::type const& t) const;
#endif

    template <typename T, typename... Args>
    T* CreateComponent(Args... args);

    void AddComponent(Component* component);

    std::vector<Component*> GetComponents() const { return m_Components; }

    template <typename T>
    T* GetComponent() const;

    void SetLocalPosition(float4 pos);
    void SetLocalPosition(float3 pos);
    void SetLocalPosition(float2 pos);
    void SetLocalPosition(float x, float y);

    void SetLocalScale(float3 scale);

    void SetRotation(float angle);
    void SetRotation(hlslpp::quaternion quat);

    hlslpp::quaternion const& GetRotation() const { return m_Rot; }

    hlslpp::float4 GetLocalPosition() const;
    hlslpp::float4 GetWorldPosition() const;
    hlslpp::float4x4 GetLocalTransform() const;
    hlslpp::float4x4 GetWorldTransform() const;

    void SetName(std::string const& name)
    {
        m_Name = name;
    }

    const char* GetName() const
    {
        return m_Name.c_str();
    }

    friend class EntityDebugOverlay;

    Identifier64 GetId() const { return m_Id; }
    EntityHandle GetParent() const { return m_Parent; }

protected:
    std::string m_Name;
    Identifier64 m_Id;
    EntityHandle m_Parent;

    std::vector<EntityHandle> m_Children;
    std::vector<Component*> m_Components;

    hlslpp::quaternion m_Rot;

    WrapperFloat4 GetPos()
    {
        return { m_Pos };
    };

    void SetPos(WrapperFloat4 pos)
    {
        m_Pos = pos;
    };

    WrapperFloat3 GetScale() const
    {
        return { m_Scale };
    };

    void SetScale(WrapperFloat3 v)
    {
        m_Scale = v;
    };

    WrapperQuat GetRotEuler() const
    {
        return { m_Rot };
    };
    void SetRotEuler(WrapperQuat v)
    {
        //_rot_euler = v;
        // m_Rot = hlslpp::euler({ _rot_euler.x, _rot_euler.y, _rot_euler.z });
        m_Rot = v.value;
    };

    hlslpp::float4 m_Pos;
    hlslpp::float3 m_Scale;
};

template <typename T, typename... Args>
T* Entity::CreateComponent(Args... args)
{
    T* comp = new T(args...);
    m_Components.push_back(comp);

    comp->OnAttach(this);

    return comp;
}

#ifdef ENABLE_RTTR
template <typename T>
T* Entity::GetComponent() const
{
    rttr::type const& info = rttr::type::get<T>();
    return static_cast<T*>(GetComponent(info));
}
#endif

} // namespace framework
