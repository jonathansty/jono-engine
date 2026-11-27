#pragma once

#include "Identifier.h"

namespace framework
{
class EntityDebugOverlay;
class Entity;
class Component;

struct ENGINE_API EntityHandle
{
    static constexpr uint64_t c_InvalidId = std::numeric_limits<uint64_t>::max();

    EntityHandle()
      : id(c_InvalidId), generation(c_InvalidId) {};
    ~EntityHandle() = default;

    uint64_t id;
    uint64_t generation;

    bool operator==(EntityHandle const& rhs)
    {
        return this->id == rhs.id && this->generation == rhs.generation;
    }

    bool operator!=(EntityHandle const& rhs)
    {
        return !(*this == rhs);
    }

    void Clear()
    {
        *this = EntityHandle();
    }

    operator bool() const
    {
        return IsValid();
    }

    bool IsValid() const;

    Entity* operator->() const;
    Entity* Get() const;

    operator Entity*()
    {
        return Get();
    }

private:
    EntityHandle(uint64_t id, uint64_t generation, std::weak_ptr<class World> world);

    // Non-Owning pointer to the world
    std::weak_ptr<class World> world;

    friend class World;
};

class ENGINE_API World final : public std::enable_shared_from_this<World>
{
public:
    using EntityId = EntityHandle;

    static std::shared_ptr<World> Create();

    World();
    ~World();

    World(World const&) = delete;

    void Init();

    void Update(float dt);

    bool IsHandleValid(EntityHandle const& handle);

    EntityHandle FindById(Identifier64 const& id) const;

    EntityHandle GetRoot() const { return m_Root; }

    EntityHandle CreateEntity(Identifier64 id = Identifier64::create_guid());

    Entity* GetEntity(EntityHandle const& id);

#ifdef ENABLE_RTTR
    template <typename T>
    T* FindFirstComponent() const
    {
        auto t = rttr::type::get<T>();
        return reinterpret_cast<T*>(FindFirstComponent(t));
    }
#endif

#ifdef ENABLE_RTTR
    Component* FindFirstComponent(rttr::type const& info) const;
#endif

    bool RemoveEntity(EntityHandle const& handle);

    void Clear();

    std::vector<Entity*> GetEntities() const
    {
        return m_Entities;
    }

    u64 GetNumberOfEntities() const;

    bool AttachTo(EntityHandle const& AttachTo, EntityHandle const& child);
    bool AttachTo(EntityHandle const& AttachTo, Component* child);

    inline bool AttachToRoot(EntityHandle const& ent)
    {
        return AttachTo(m_Root, ent);
    }

private:
    EntityHandle m_Root;

    std::vector<uint64_t> m_FreeList;
    std::vector<uint64_t> m_DeletionList;

    // Storage
    std::vector<Entity*> m_Entities;
    std::vector<uint64_t> m_Generation;

    std::unordered_map<Identifier64, EntityHandle> m_EntitiesById;

    friend class EntityDebugOverlay;
};
} // namespace framework
