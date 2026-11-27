#include "engine.pch.h"

#include "World.h"

#include "Component.h"
#include "Entity.h"

using namespace framework;

EntityHandle::EntityHandle(uint64_t id, uint64_t generation, std::weak_ptr<World> world)
  : id(id)
  , generation(generation)
  , world(world)
{
}

bool EntityHandle::IsValid() const
{
    if (world.expired())
        return false;

    auto p_world = world.lock();
    return p_world->IsHandleValid(*this);
}

Entity* EntityHandle::operator->() const
{
    return Get();
}

Entity* EntityHandle::Get() const
{
    if (IsValid())
    {
        auto p_world = world.lock();
        return p_world->GetEntity(*this);
    }
    return nullptr;
}

World::World()
  : m_Root()
{
    m_Entities.reserve(1000);
    m_Generation.reserve(1000);
}

World::~World()
{
    for (Entity* it : m_Entities)
    {
        delete it;
    }

    m_Entities.clear();
    m_Generation.clear();
}

void World::Update(float dt)
{
    for (uint64_t const& id : m_DeletionList)
    {
        // Free the entity
        delete m_Entities[id];
        m_Entities[id] = nullptr;

        // Add this slot to the free list
        m_FreeList.push_back(id);
    }
    m_DeletionList.clear();

    for (auto it : m_Entities)
    {
        if (it)
        {
            it->Update(dt);
        }
    }
}

bool World::IsHandleValid(EntityHandle const& handle)
{
    return handle.id < m_Generation.size() && m_Generation[handle.id] == handle.generation;
}

Entity* World::GetEntity(EntityHandle const& id)
{
    assert(id.id >= 0 && id.id < m_Entities.size());
    if (id.generation != m_Generation[id.id])
        return nullptr;

    return m_Entities[id.id];
}

#ifdef ENABLE_RTTR
Component* World::FindFirstComponent(rttr::type const& info) const
{
    for (std::size_t i = 0; i < m_Entities.size(); ++i)
    {
        if (m_Entities[i])
        {
            if (auto comp = m_Entities[i]->GetComponent(info); comp)
            {
                return comp;
            }
        }
    }

    return nullptr;
}
#endif

bool World::RemoveEntity(EntityHandle const& handle)
{
    // Check if this id hasn't been queued yet for debugging
    // and then queue it up for deletion in the update loop
    auto it = std::find(m_DeletionList.begin(), m_DeletionList.end(), handle.id);
    assert(it == m_DeletionList.end());
    m_DeletionList.push_back(handle.id);

    m_EntitiesById[handle->GetId()].Clear();

    ++m_Generation[handle.id];

    return true;
}

bool framework::World::AttachTo(EntityHandle const& AttachTo, EntityHandle const& child)
{
    auto current_parent = m_Entities[child.id]->m_Parent;
    if (current_parent)
    {
        current_parent->m_Children.erase(std::find(current_parent->m_Children.begin(), current_parent->m_Children.end(), child));
    }

    m_Entities[child.id]->m_Parent = AttachTo;

    // update parent
    m_Entities[AttachTo.id]->m_Children.push_back(child);

    return true;
}

bool framework::World::AttachTo(EntityHandle const& AttachTo, Component* child)
{
    if (child->m_Parent)
    {
        child->OnDetach(child->m_Parent);
    }

    m_Entities[AttachTo.id]->AddComponent(child);

    // attach to new parent
    child->m_Parent = m_Entities[AttachTo.id];
    child->OnAttach(m_Entities[AttachTo.id]);

    return true;
}

std::shared_ptr<framework::World> World::Create()
{
    auto world = std::make_shared<World>();
    world->Init();
    return world;
}

void framework::World::Init()
{
    // Create the root entity
    Entity* ent = new Entity();

    std::size_t id = m_Entities.size();

    // If we have free slots
    if (!m_FreeList.empty())
    {
        id = m_FreeList[m_FreeList.size() - 1];
        m_FreeList.pop_back();
    }
    // No free slots means we need to create some
    else
    {
        m_Entities.push_back(ent);
    }

    // Update our generation it's size
    if (m_Generation.size() <= id)
    {
        // TODO: Abstract vector resizing to be more robust
        m_Generation.resize(id + 1000, 0);
    }

    auto w = shared_from_this();
    auto handle = EntityHandle(id, m_Generation[id], w);
    m_Root = handle;
    m_Root->SetName("Root");
}

void framework::World::Clear()
{
    m_DeletionList.clear();
    m_FreeList.clear();

    // Clear all the children of our root
    m_Root->m_Children.clear();

    // process each entity except our root
    for (uint64_t id = 1; id < m_Entities.size(); ++id)
    {
        // Free the entity
        delete m_Entities[id];
        m_Entities[id] = nullptr;

        // Invalidate the generation for all entities
        ++m_Generation[id];
    }

    m_EntitiesById.clear();
    m_Entities.resize(1);
}

EntityHandle framework::World::CreateEntity(Identifier64 id)
{
    Entity* obj = new Entity();
    obj->m_Id = id;

    std::size_t idx = m_Entities.size();

    // If we have free slots
    if (!m_FreeList.empty())
    {
        idx = m_FreeList[m_FreeList.size() - 1];
        m_FreeList.pop_back();

        // If we end up asserting here this means something hasn't properly cleared our entity list
        assert(m_Entities[idx] == nullptr);
        m_Entities[idx] = obj;
    }
    // No free slots means we need to create some
    else
    {
        m_Entities.push_back(obj);
    }

    // Update our generation it's size
    if (m_Generation.size() <= idx)
    {
        m_Generation.resize(idx + 1000, 0);
    }

    auto w = shared_from_this();
    auto handle = EntityHandle(idx, m_Generation[idx], w);

    m_EntitiesById[obj->GetId()] = handle;

    return handle;
}

EntityHandle framework::World::FindById(Identifier64 const& id) const
{
    auto it = m_EntitiesById.find(id);
    if (it != m_EntitiesById.end())
    {
        return it->second;
    }
    return {};
}

u64 framework::World::GetNumberOfEntities() const
{
    return std::count_if(m_Entities.begin(), m_Entities.end(), [](Entity* ent)
        { return ent; });
}
