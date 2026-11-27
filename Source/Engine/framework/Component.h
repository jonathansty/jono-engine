#pragma once
#ifdef ENABLE_RTTR
#include <rttr/registration>
#endif

namespace framework
{
class Entity;

class ENGINE_API Component
{
    friend class World;

#ifdef ENABLE_RTTR
    RTTR_REGISTRATION_FRIEND
    RTTR_ENABLE()
#endif

public:
    Component();

    virtual ~Component();

    virtual void OnAttach(Entity* ent) { m_Parent = ent; }
    virtual void OnDetach(Entity* ent) { m_Parent = nullptr; }

    virtual void Update(float dt) {}
    virtual void Render() {}

    bool IsActive() const { return m_Active; }
    Entity* GetEntity() const
    {
        return m_Parent;
    }

private:
    bool m_Active;
    Entity* m_Parent;

    friend class EntityDebugOverlay;
};

} // namespace framework