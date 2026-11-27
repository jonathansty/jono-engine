#pragma once

#include "Identifier.h"

namespace Framework
{
class EntityDebugOverlay;
class Entity;
class Component;

struct ENGINE_API EntityHandle
{
    static constexpr u64 c_invalid_id = std::numeric_limits<u64>::max();

    EntityHandle() = default;
    ~EntityHandle() = default;

    u64 id = c_invalid_id;
    u64 generation = c_invalid_id;

    bool operator==(EntityHandle const& rhs) const
    {
        return id == rhs.id && generation == rhs.generation;
    }

    bool operator!=(EntityHandle const& rhs) const
    {
        return !(*this == rhs);
    }

    void clear()
    {
        *this = EntityHandle();
    }

    operator bool() const
    {
        return is_valid();
    }

    bool is_valid() const;

    Entity* operator->() const;
    Entity* get() const;

    operator Entity*() const
    {
        return get();
    }

private:
    EntityHandle(u64 id, u64 generation, std::weak_ptr<class World> world);

    // Non-owning pointer to the world
    std::weak_ptr<class World> m_world;

    friend class World;
};

class ENGINE_API World final : public std::enable_shared_from_this<World>
{
public:
    using EntityId = EntityHandle;

    static std::shared_ptr<World> create();

    World();
    ~World();

    World(World const&) = delete;
    World& operator=(World const&) = delete;

    void init();

    void update(f32 dt);

    bool is_handle_valid(EntityHandle const& handle) const;

    EntityHandle find_by_id(Identifier64 const& id) const;

    EntityHandle get_root() const { return m_root; }

    EntityHandle create_entity(Identifier64 id = Identifier64::create_guid());

    Entity* get_entity(EntityHandle const& id) const;

#ifdef ENABLE_RTTR
    template <typename T>
    T* find_first_component() const
    {
        auto t = rttr::type::get<T>();
        return reinterpret_cast<T*>(find_first_component(t));
    }

    Component* find_first_component(rttr::type const& info) const;
#endif

    bool remove_entity(EntityHandle const& handle);

    void clear();

    std::vector<Entity*> get_entities() const
    {
        return m_entities;
    }

    u64 get_number_of_entities() const;

    bool attach_to(EntityHandle const& parent, EntityHandle const& child);
    bool attach_to(EntityHandle const& parent, Component* child);

    bool attach_to_root(EntityHandle const& ent)
    {
        return attach_to(m_root, ent);
    }

private:
    EntityHandle m_root;

    std::vector<u64> m_free_list;
    std::vector<u64> m_deletion_list;

    // Storage
    std::vector<Entity*> m_entities;
    std::vector<u64> m_generation;

    std::unordered_map<Identifier64, EntityHandle> m_entities_by_id;

    friend class EntityDebugOverlay;
};
} // namespace Framework
