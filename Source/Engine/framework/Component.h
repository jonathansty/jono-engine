#pragma once
#ifdef ENABLE_RTTR
#include <rttr/registration>
#endif

namespace Framework
{
class Entity;
class EntityDebugOverlay;

class ENGINE_API Component
{
    friend class World;
    friend class EntityDebugOverlay;

#ifdef ENABLE_RTTR
    RTTR_REGISTRATION_FRIEND
    RTTR_ENABLE()
#endif

public:
    Component();
    virtual ~Component();

    virtual void on_attach(Entity* ent) { m_parent = ent; }
    virtual void on_detach(Entity* ent) { m_parent = nullptr; }

    virtual void update(f32 dt) {}
    virtual void render() {}

    bool is_active() const { return m_active; }
    Entity* get_entity() const { return m_parent; }

private:
    bool m_active = true;
    Entity* m_parent = nullptr;
};

} // namespace Framework
