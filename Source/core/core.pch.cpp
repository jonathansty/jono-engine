#include "core.pch.h"
#include <TaskScheduler.h>

namespace Tasks
{
static std::unique_ptr<enki::TaskScheduler> s_scheduler;

enki::TaskScheduler* get_scheduler()
{
    if (!s_scheduler)
    {
        s_scheduler = std::make_unique<enki::TaskScheduler>();
    }
    return s_scheduler.get();
}

} // namespace Tasks
