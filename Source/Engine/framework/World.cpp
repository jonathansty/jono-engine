#include "engine.pch.h"

#include "World.h"
#include <algorithm>

#include "Component.h"
#include "Entity.h"

namespace Framework
{

EntityHandle::EntityHandle(u64 id, u64 generation, std::weak_ptr<World> world)
  : id(id)
  , generation(generation)
  , m_world(world)
{
}

bool EntityHandle::is_valid() const
{
    if (m_world.expired())
        return false;

    auto p_world = m_world.lock();
    return p_world->is_handle_valid(*this);
}

Entity* EntityHandle::operator->() const
{
    return get();
}

Entity* EntityHandle::get() const
{
    if (is_valid())
    {
        auto p_world = m_world.lock();
        return p_world->get_entity(*this);
    }
    return nullptr;
}

World::World()
{
    m_entities.reserve(1000);
    m_generation.reserve(1000);
}

World::~World()
{
    for (Entity* it : m_entities)
    {
        delete it;
    }

    m_entities.clear();
    m_generation.clear();
}

void World::update(f32 dt)
{
    for (u64 const& id : m_deletion_list)
    {
        // Free the entity
        delete m_entities[id];
        m_entities[id] = nullptr;

        // Add this slot to the free list
        m_free_list.push_back(id);
    }
    m_deletion_list.clear();

    for (auto it : m_entities)
    {
        if (it)
        {
            it->update(dt);
        }
    }
}

bool World::is_handle_valid(EntityHandle const& handle) const
{
    return handle.id < m_generation.size() && m_generation[handle.id] == handle.generation;
}

Entity* World::get_entity(EntityHandle const& id) const
{
    assert(id.id < m_entities.size());
    if (id.generation != m_generation[id.id])
        return nullptr;

    return m_entities[id.id];
}

bool World::remove_entity(EntityHandle const& handle)
{
    if (!is_handle_valid(handle) || handle == m_root)
    {
        return false;
    }

    auto it = std::find(m_deletion_list.begin(), m_deletion_list.end(), handle.id);
    if (it != m_deletion_list.end())
    {
        return false;
    }

    Entity* ent = m_entities[handle.id];
    if (ent)
    {
        // Recursively remove children first (copy list since removal mutates it)
        std::vector<EntityHandle> const children = ent->m_children;
        for (EntityHandle const& child : children)
        {
            remove_entity(child);
        }

        if (EntityHandle current_parent = ent->m_parent; current_parent.is_valid())
        {
            auto& siblings = current_parent->m_children;
            if (auto sib_it = std::find(siblings.begin(), siblings.end(), handle); sib_it != siblings.end())
            {
                siblings.erase(sib_it);
            }
        }
        ent->m_parent.clear();
        m_entities_by_id[ent->get_id()].clear();
    }

    m_deletion_list.push_back(handle.id);
    ++m_generation[handle.id];

    return true;
}

bool World::attach_to(EntityHandle const& parent, EntityHandle const& child)
{
    if (!is_handle_valid(parent) || !is_handle_valid(child) || parent == child || child == m_root)
    {
        return false;
    }

    // Prevent parenting an entity under one of its own descendants (cycle check)
    for (EntityHandle cursor = parent; cursor.is_valid(); cursor = m_entities[cursor.id]->m_parent)
    {
        if (cursor == child)
        {
            return false;
        }
    }

    EntityHandle current_parent = m_entities[child.id]->m_parent;
    if (current_parent == parent)
    {
        return true;
    }
    if (current_parent.is_valid())
    {
        auto& siblings = current_parent->m_children;
        if (auto it = std::find(siblings.begin(), siblings.end(), child); it != siblings.end())
        {
            siblings.erase(it);
        }
    }

    m_entities[child.id]->m_parent = parent;
    m_entities[parent.id]->m_children.push_back(child);

    return true;
}

bool World::attach_to(EntityHandle const& parent, Component* child)
{
    if (child->m_parent)
    {
        child->on_detach(child->m_parent);
    }

    m_entities[parent.id]->add_component(child);

    // attach to new parent
    child->m_parent = m_entities[parent.id];
    child->on_attach(m_entities[parent.id]);

    return true;
}

std::shared_ptr<World> World::create()
{
    auto world = std::make_shared<World>();
    world->init();
    return world;
}

void World::init()
{
    // Create the root entity
    Entity* ent = new Entity();

    std::size_t id = m_entities.size();

    // If we have free slots
    if (!m_free_list.empty())
    {
        id = m_free_list[m_free_list.size() - 1];
        m_free_list.pop_back();
    }
    // No free slots means we need to create some
    else
    {
        m_entities.push_back(ent);
    }

    // Update our generation vector size
    if (m_generation.size() <= id)
    {
        // TODO: Abstract vector resizing to be more robust
        m_generation.resize(id + 1000, 0);
    }

    auto w = shared_from_this();
    auto handle = EntityHandle(id, m_generation[id], w);
    m_root = handle;
    m_root->set_name("Root");
}

void World::clear()
{
    m_deletion_list.clear();
    m_free_list.clear();

    // Clear all the children of our root
    m_root->m_children.clear();

    // process each entity except our root
    for (u64 id = 1; id < m_entities.size(); ++id)
    {
        // Free the entity
        delete m_entities[id];
        m_entities[id] = nullptr;

        // Invalidate the generation for all entities
        ++m_generation[id];
    }

    m_entities_by_id.clear();
    m_entities.resize(1);
}

EntityHandle World::create_entity(Identifier64 id)
{
    Entity* obj = new Entity();
    obj->m_id = id;

    std::size_t idx = m_entities.size();

    // If we have free slots
    if (!m_free_list.empty())
    {
        idx = m_free_list[m_free_list.size() - 1];
        m_free_list.pop_back();

        // If we end up asserting here this means something hasn't properly cleared our entity list
        assert(m_entities[idx] == nullptr);
        m_entities[idx] = obj;
    }
    // No free slots means we need to create some
    else
    {
        m_entities.push_back(obj);
    }

    // Update our generation vector size
    if (m_generation.size() <= idx)
    {
        m_generation.resize(idx + 1000, 0);
    }

    auto w = shared_from_this();
    auto handle = EntityHandle(idx, m_generation[idx], w);

    m_entities_by_id[obj->get_id()] = handle;

    return handle;
}

EntityHandle World::find_by_id(Identifier64 const& id) const
{
    auto it = m_entities_by_id.find(id);
    if (it != m_entities_by_id.end())
    {
        return it->second;
    }
    return {};
}

u64 World::get_number_of_entities() const
{
    return std::count_if(m_entities.begin(), m_entities.end(), [](Entity* ent)
        { return ent; });
}

} // namespace Framework
