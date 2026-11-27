#include "engine.pch.h"

#include "ResourceLoader.h"
#include "Resource.h"

ResourceLoader::ResourceLoader()
{
}

ResourceLoader::~ResourceLoader()
{
}

void ResourceLoader::unload_all()
{
    m_cache.clear();
}

void ResourceLoader::wait_for(std::shared_ptr<Resource> resource)
{
    if (resource->get_status() == ResourceStatus::Loading)
    {
        std::unique_lock lk{ resource->m_loaded_mtx };
        resource->m_loaded_cv.wait(lk);
    }
}

void ResourceLoader::update()
{
    JONO_EVENT();
    MEMORY_TAG(MemoryCategory::ResourceLoading);
    std::lock_guard<std::mutex> l{ m_task_lock };
    for (auto it = m_tasks.begin(); it != m_tasks.end();)
    {
        if ((*it)->GetIsComplete())
        {
            it = m_tasks.erase(it);
        }
        else
        {
            ++it;
        }
    }

    std::vector<ResourceCache::iterator> models_to_remove;
    for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
    {
        if (it->second.use_count() == 1)
        {
            models_to_remove.push_back(it);
        }
    }

    for (auto it : models_to_remove)
    {
        LOG_VERBOSE(IO, "Unloading \"{}\"", it->second->get_name());
        m_cache.erase(it);
    }
}

void CompletionActionMarkLoaded::OnDependenciesComplete(enki::TaskScheduler* task_scheduler, u32 thread_num)
{
    ICompletable::OnDependenciesComplete(task_scheduler, thread_num);
    LOG_VERBOSE(IO, "Asset finished loading. (\"{}\")", m_resource->get_name());
    m_resource->set_status(ResourceStatus::Loaded);
}
