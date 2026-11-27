#pragma once

#include "core/Types.h"

#include "framework/World.h"

#ifdef ENABLE_RTTR
// Component versioning helper
#include <rttr/registration>
struct Versioning
{
    static rttr::detail::metadata version(u32 id)
    {
        return rttr::detail::metadata(Versioning::get_key(), id);
    }

    static char const* get_key() { return "version"; }
};
#endif

namespace Framework
{

class EntityDebugOverlay;
class Component;

class ENGINE_API Entity
{
#ifdef ENABLE_RTTR
    RTTR_REGISTRATION_FRIEND;
#endif
    friend class World;
    friend class EntityDebugOverlay;

public:
    Entity();
    explicit Entity(float2 pos);
    explicit Entity(float3 pos);

    virtual ~Entity();

    // Helper to update the entire entity and its components
    // #TODO: This should be managed by systems instead
    virtual void update(f32 dt);

// Create a component from a type
#ifdef ENABLE_RTTR
    Component* create_component(rttr::type const& t);

    Component* get_component(rttr::type const& t) const;
#endif

    template <typename T, typename... Args>
    T* create_component(Args... args);

    void add_component(Component* component);

    std::vector<Component*> get_components() const { return m_components; }

    template <typename T>
    T* get_component() const;

    void set_local_position(float4 pos);
    void set_local_position(float3 pos);
    void set_local_position(float2 pos);
    void set_local_position(f32 x, f32 y);

    void set_local_scale(float3 scale);

    void set_rotation(f32 angle);
    void set_rotation(hlslpp::quaternion quat);

    hlslpp::quaternion const& get_rotation() const { return m_rot; }

    hlslpp::float4 get_local_position() const;
    hlslpp::float4 get_world_position() const;
    hlslpp::float4x4 get_local_transform() const;
    hlslpp::float4x4 get_world_transform() const;

    void set_name(std::string const& name)
    {
        m_name = name;
    }

    char const* get_name() const
    {
        return m_name.c_str();
    }

    Identifier64 get_id() const { return m_id; }
    EntityHandle get_parent() const { return m_parent; }

protected:
    WrapperFloat4 get_pos() const
    {
        return { m_pos };
    }

    void set_pos(WrapperFloat4 pos)
    {
        m_pos = pos;
    }

    WrapperFloat3 get_scale() const
    {
        return { m_scale };
    }

    void set_scale(WrapperFloat3 v)
    {
        m_scale = v;
    }

    WrapperQuat get_rot_euler() const
    {
        return { m_rot };
    }

    void set_rot_euler(WrapperQuat v)
    {
        m_rot = v.value;
    }

    std::string m_name;
    Identifier64 m_id;
    EntityHandle m_parent;

    std::vector<EntityHandle> m_children;
    std::vector<Component*> m_components;

    hlslpp::quaternion m_rot = hlslpp::quaternion::identity();
    hlslpp::float4 m_pos = hlslpp::float4(0.0f, 0.0f, 0.0f, 1.0f);
    hlslpp::float3 m_scale = hlslpp::float3(1.0f, 1.0f, 1.0f);
};

template <typename T, typename... Args>
T* Entity::create_component(Args... args)
{
    T* comp = new T(args...);
    m_components.push_back(comp);

    comp->on_attach(this);

    return comp;
}

#ifdef ENABLE_RTTR
template <typename T>
T* Entity::get_component() const
{
    rttr::type const& info = rttr::type::get<T>();
    return static_cast<T*>(get_component(info));
}
#endif

} // namespace Framework
