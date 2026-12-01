
template <typename T>
std::shared_ptr<T> ResourceLoader::load(typename T::init_parameters params, bool dependency_load, bool blocking)
{
    MEMORY_TAG(MemoryCategory::ResourceLoading);

    LOG_VERBOSE(IO, "Load request {}", params.to_string());
    std::size_t h = std::hash<typename T::init_parameters>{}(params);

    {
        std::lock_guard lock{ m_cache_lock };
        if (auto it = m_cache.find(h); it != m_cache.end())
        {
            LOG_VERBOSE(IO, "Returned cached copy for {}", params.to_string());

            if (blocking)
            {
                it->second->wait_for_load();
            }

            return std::static_pointer_cast<T>(it->second);
        }
    }

    std::shared_ptr<T> res = std::make_shared<T>(params);
    {
        std::lock_guard lock{ m_cache_lock };
        m_cache[h] = res;
    }

    res->set_status(ResourceStatus::Loading);

    if (blocking)
    {
        bool result = res->load(nullptr);
        if (!result)
        {
            res->set_status(ResourceStatus::Error);
            return nullptr;
        }
        res->set_status(ResourceStatus::Loaded);
    }
    else
    {
        std::unique_ptr<enki::ITaskSet> set = std::make_unique<LoadResourceTask<T>>(res);
        Tasks::get_scheduler()->AddTaskSetToPipe(set.get());

        {
            std::lock_guard<std::mutex> l{ m_task_lock };
            m_tasks.push_back(std::move(set));
        }
    }

    return res;
}
