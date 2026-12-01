#pragma once

#include "core/Types/TypeManager.h"

namespace Framework
{
class Entity;
class EntityDebugOverlay;

class ENGINE_API Component
{
    CLASS_BASE(Component)

    friend class World;
    friend class EntityDebugOverlay;

public:
    Component();
    virtual ~Component();

    virtual void on_attach(Entity* ent) { m_parent = ent; }
    virtual void on_detach(Entity* ent) { m_parent = nullptr; }

    virtual void update(f32 dt) {}
    virtual void render() {}

    bool is_active() const { return m_active; }
    void set_active(bool active) { m_active = active; }
    Entity* get_entity() const { return m_parent; }

    static void register_fields(TypeBuilder<Component>& builder);

protected:
    bool m_active = true;
    Entity* m_parent = nullptr;
};

} // namespace Framework
