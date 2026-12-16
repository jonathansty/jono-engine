#pragma once

struct MemoryAllocationInfo
{
    size_t size;
};

enum class MemoryCategory : u32
{
    None,
    Core,
    Graphics,
    Game,
    ResourceLoading,
    Debug,
    Count
};
ENUM_UNDERLYING_TYPE(MemoryCategory)

CORE_API char const* memory_category_to_string(MemoryCategory category);

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4251)
#endif

class CORE_API MemoryTracker final
{
public:
    static void init();
    bool should_track() const;

    void track_allocation(void* mem, size_t size);
    void track_deallocation(void* mem);

    void dump_leak_info();

    MemoryCategory m_current_category = MemoryCategory::None;

    std::mutex m_tracking_lock;
    std::unordered_map<void*, MemoryAllocationInfo> m_allocation_map[*MemoryCategory::Count];
    u64 m_total_per_category[*MemoryCategory::Count]{};

    std::unordered_map<void*, MemoryCategory> m_allocation_to_category;
    std::atomic<s64> m_current_allocs = 0;
    std::atomic<u64> m_total_memory_usage = 0;

    std::atomic<u64> m_total_allocated = 0;
    std::atomic<u64> m_total_freed = 0;
};

CORE_API MemoryTracker* get_memory_tracker();

struct MemoryTag final
{
    MemoryCategory m_prev;
    MemoryTag(MemoryCategory category)
    {
        m_prev = get_memory_tracker()->m_current_category;
        get_memory_tracker()->m_current_category = category;
    }

    ~MemoryTag()
    {
        get_memory_tracker()->m_current_category = m_prev;
    }
};
#define MEMORY_TAG(cat) MemoryTag _mem_tag##__COUNTER__ = MemoryTag(cat)

#ifdef _MSC_VER
#pragma warning(pop)
#endif
