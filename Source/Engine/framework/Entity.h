#pragma once

#include "core/MathTypes.h"
#include "core/Types.h"

#include "framework/World.h"

namespace Framework
{

class EntityDebugOverlay;
class Component;

class ENGINE_API Entity
{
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

    template <typename T, typename... Args>
    T* create_component(Args... args);

    void add_component(Component* component);

    std::vector<Component*> get_components() const { return m_components; }

    void set_local_position(float4 pos);
    void set_local_position(float3 pos);
    void set_local_position(float2 pos);
    void set_local_position(f32 x, f32 y);

    void set_local_scale(float3 scale);

    void set_rotation(f32 angle);
    void set_rotation(hlslpp::quaternion quat);

    hlslpp::quaternion const& get_rotation() const { return m_rot; }
    hlslpp::float3 const& get_local_scale() const { return m_scale; }

    hlslpp::float4 get_local_position() const;
    hlslpp::float4 get_world_position() const;
    // Rotation of this entity in world space (parent rotations included, parent scale ignored).
    hlslpp::quaternion get_world_rotation() const;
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
    std::vector<EntityHandle> const& get_children() const { return m_children; }

protected:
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

} // namespace Framework
