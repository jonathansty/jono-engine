#include "engine.pch.h"

#include "Resource.h"

Resource::Resource()
  : m_status(ResourceStatus::Error)
{
}

Resource::~Resource()
{
}

ResourceStatus Resource::get_status() const
{
    return m_status;
}

void Resource::set_status(ResourceStatus status)
{
    if (status == m_status)
    {
        return;
    }

    m_status = status;
    if (status == ResourceStatus::Loaded)
    {
        m_loaded_cv.notify_all();
    }
}

void Resource::wait_for_load()
{
    if (m_status != ResourceStatus::Loaded)
    {
        std::unique_lock<std::mutex> lk{ m_loaded_mtx };
        m_loaded_cv.wait(lk);
    }
}
