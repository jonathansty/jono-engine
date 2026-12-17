#pragma once

#include <memory>
#include <span>
#include <type_traits>

// Linear (bump) allocator for data that lives for exactly one frame.
//
// Lifetime rule: reset() invalidates everything allocated since the previous reset(). It only rewinds an offset and runs
// no destructors, so:
// - Only trivially destructible types may live in the arena (alloc_array/create enforce this with a static_assert).
// - Nothing in the arena may own memory elsewhere (no std::vector, std::string, std::shared_ptr). Raw pointers to objects
//   owned by someone else are fine, as long as that owner keeps them alive until the arena is reset again
//   (the render frame keeps them in a deferred-release list for exactly that reason).
//
// Threading: not thread safe. One thread fills the arena, then hands it to a reader across a synchronisation point
// (a semaphore release/acquire), and nobody touches it again until it comes back.
//
// Capacity is one fixed block reserved up front. Running out is a bug: it asserts and returns nullptr. Use
// get_high_water() to size the block.
class ENGINE_API FrameArena final
{
public:
    static constexpr size_t c_default_capacity = 4 * 1024 * 1024;

    explicit FrameArena(size_t capacity = c_default_capacity);
    ~FrameArena();

    FrameArena(FrameArena const&) = delete;
    FrameArena& operator=(FrameArena const&) = delete;

    // Raw allocation. align must be a power of two. Memory is uninitialised.
    void* alloc(size_t size, size_t align);

    // Allocates and default-constructs count objects. Returns an empty span for count == 0.
    template <typename T>
    std::span<T> alloc_array(size_t count)
    {
        static_assert(std::is_trivially_destructible_v<T>, "FrameArena::reset() runs no destructors");
        if (count == 0)
        {
            return {};
        }

        T* data = static_cast<T*>(alloc(sizeof(T) * count, alignof(T)));
        if (!data)
        {
            return {};
        }
        std::uninitialized_default_construct_n(data, count);
        return { data, count };
    }

    // Allocates and constructs one object.
    template <typename T, typename... Args>
    T* create(Args&&... args)
    {
        static_assert(std::is_trivially_destructible_v<T>, "FrameArena::reset() runs no destructors");
        void* mem = alloc(sizeof(T), alignof(T));
        return mem ? new (mem) T(std::forward<Args>(args)...) : nullptr;
    }

    // Invalidates every allocation. In debug builds the used bytes are filled with 0xCD so stale reads stand out.
    void reset();

    size_t get_capacity() const { return m_capacity; }
    size_t get_used() const { return m_offset; }

    // Highest get_used() seen across all frames
    size_t get_high_water() const { return m_high_water; }

private:
    static constexpr size_t c_block_alignment = 64;

    std::byte* m_block = nullptr;
    size_t m_capacity = 0;
    size_t m_offset = 0;
    size_t m_high_water = 0;
};
