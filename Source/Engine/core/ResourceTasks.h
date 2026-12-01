#pragma once

#include <TaskScheduler.h>

struct CompletionActionMarkLoaded final : enki::ICompletable
{
    enki::Dependency m_dependency;

    // Resource to mark as loaded
    std::shared_ptr<Resource> m_resource;

    void OnDependenciesComplete(enki::TaskScheduler* task_scheduler, u32 thread_num) override;
};

template <typename T>
struct LoadResourceTask final : public enki::ITaskSet
{
    LoadResourceTask(std::shared_ptr<T> resource)
      : m_resource(resource)
    {
    }

    ~LoadResourceTask() override = default;

    std::shared_ptr<T> m_resource;
    std::function<void(std::shared_ptr<T>)> m_complete;

    void ExecuteRange(enki::TaskSetPartition range, u32 thread_num) override
    {
        MEMORY_TAG(MemoryCategory::ResourceLoading);
        m_resource->set_status(ResourceStatus::Loading);
        m_resource->load(this);
        m_resource->set_status(ResourceStatus::Loaded);

        if (m_complete)
        {
            m_complete(m_resource);
        }
    }
};
