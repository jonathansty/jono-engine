#pragma once

#include "ResourceTypes.h"
#include <TaskScheduler.h>

// template resource class
class Resource
{
public:
    Resource();

    virtual ~Resource();

    ResourceStatus get_status() const;

    bool is_loaded() const
    {
        return m_status == ResourceStatus::Loaded;
    }

    virtual bool load(enki::ITaskSet* parent) = 0;

    virtual std::string get_name() const { return ""; }

    void set_status(ResourceStatus status);

    void wait_for_load();

private:
    std::atomic<ResourceStatus> m_status{ ResourceStatus::Error };

    std::mutex m_loaded_mtx;
    std::condition_variable m_loaded_cv;

    friend class ResourceLoader;
    friend struct CompletionActionMarkLoaded;
};
