#include "core.pch.h"
#include "Memory.h"
#include <source_location>

static std::atomic<bool> s_initialised = false;
static char s_reserved_memory[sizeof(MemoryTracker)] = {};
thread_local static bool s_should_track = true;
thread_local static MemoryTracker* s_tracker = nullptr;

bool is_tracker_initialised()
{
    return s_initialised;
}

MemoryTracker* get_memory_tracker()
{
    if (s_tracker == nullptr)
    {
        s_tracker = reinterpret_cast<MemoryTracker*>(s_reserved_memory);
    }

    return s_tracker;
}

void* operator new(size_t size)
{
    void* result = std::malloc(size);

    if (s_initialised)
    {
        get_memory_tracker()->track_allocation(result, size);
    }
    return result;
}

void* operator new[](size_t size)
{
    void* result = std::malloc(size);

    if (s_initialised)
    {
        get_memory_tracker()->track_allocation(result, size);
    }
    return result;
}

void operator delete(void* mem)
{
    if (s_initialised)
    {
        get_memory_tracker()->track_deallocation(mem);
    }
    std::free(mem);
}

void operator delete[](void* mem)
{
    if (s_initialised)
    {
        get_memory_tracker()->track_deallocation(mem);
    }
    std::free(mem);
}

char const* memory_category_to_string(MemoryCategory category)
{
    static char const* const c_values[] = {
        "None",
        "Core",
        "Graphics",
        "Game",
        "ResourceLoading",
        "Debug"
    };
    return c_values[*category];
}

void MemoryTracker::init()
{
    if (!s_initialised)
    {
        new (s_reserved_memory) MemoryTracker();
        s_initialised = true;
    }
}

bool MemoryTracker::should_track() const
{
    return s_initialised && s_should_track;
}

struct ScopedMemTrackDisable
{
    ScopedMemTrackDisable()
    {
        s_should_track = false;
    }
    ~ScopedMemTrackDisable()
    {
        s_should_track = true;
    }
};

void MemoryTracker::track_allocation(void* mem, size_t size)
{
    if (!should_track())
        return;

    std::lock_guard lock{ m_tracking_lock };
    ScopedMemTrackDisable mem_track_disable;

    // If this is not in a category then we didn't track this allocation
    {
        m_allocation_to_category[mem] = m_current_category;

        m_current_allocs += 1;
        m_total_memory_usage += size;
        m_total_allocated += size;
        m_total_per_category[*m_current_category] += size;

        MemoryAllocationInfo info{};
        info.size = size;
        m_allocation_map[*m_current_category][mem] = std::move(info);
    }
}

void MemoryTracker::track_deallocation(void* mem)
{
    if (!should_track())
        return;

    std::lock_guard lock{ m_tracking_lock };
    ScopedMemTrackDisable mem_track_disable;

    if (auto it = m_allocation_to_category.find(mem); it != m_allocation_to_category.end())
    {
        MemoryCategory const& category = m_allocation_to_category[mem];
        MemoryAllocationInfo const& info = m_allocation_map[*category][mem];

        m_total_memory_usage -= info.size;
        m_total_freed += info.size;
        m_total_per_category[*category] -= info.size;
        m_current_allocs -= 1;

        m_allocation_map[*category].erase(mem);
        m_allocation_to_category.erase(mem);
    }
}

void MemoryTracker::dump_leak_info()
{
    // for(u32 i = 0; i < *MemoryCategory::Count; ++i)
    //{
    //	if (!_allocation_map[i].empty())
    //	{
    //		std::vector<std::pair<void*, MemoryAllocationInfo>> sorted;
    //		sorted.reserve(_allocation_map[i].size());
    //		std::for_each(_allocation_map[i].begin(), _allocation_map[i].end(), [&sorted](auto const& pair)
    //			{ sorted.push_back(pair); });

    //		std::sort(sorted.begin(), sorted.end(), [](auto const& lhs, auto const& rhs) {
    //					return lhs.second.size < rhs.second.size;
    //		});

    //		FAILMSG("Memory leaks detected.");

    //		fmt::print("Total Allocations: {}\n", _current_allocs);
    //		// Dump memory leaks
    //		for (std::pair<void*, MemoryAllocationInfo> mem : sorted)
    //		{
    //			fmt::print("Add: {} | Size: {} \n", mem.first, mem.second.size);
    //		}
    //	}
    //}
}
