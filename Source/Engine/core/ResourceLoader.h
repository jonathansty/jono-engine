#pragma once

#include "singleton.h"

#include "Logging.h"
#include "Memory.h"

#include "CachedResource.h"
#include "Resource.h"
#include "ResourceTypes.h"

#include "ResourceTasks.h"

class ResourceLoader final : public TSingleton<ResourceLoader>
{
public:
    using ResourceCache = std::map<std::size_t, std::shared_ptr<Resource>>;

    ResourceLoader();
    ~ResourceLoader() override;

    void unload_all();

    void wait_for(std::shared_ptr<Resource> resource);

    void update();

    template <typename T>
    std::shared_ptr<T> load(typename T::init_parameters parameters, bool dependency_load, bool blocking = false);

private:
    std::mutex m_cache_lock;
    ResourceCache m_cache;

    std::mutex m_task_lock;
    std::list<std::unique_ptr<enki::ITaskSet>> m_tasks;
};

#include "ResourceLoader.inl"
