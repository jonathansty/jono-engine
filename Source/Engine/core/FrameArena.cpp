#include "engine.pch.h"
#include "FrameArena.h"

#include <bit>
#include <new>

FrameArena::FrameArena(size_t capacity)
  : m_capacity(capacity)
{
    m_block = static_cast<std::byte*>(::operator new(capacity, std::align_val_t{ c_block_alignment }));
}

FrameArena::~FrameArena()
{
    ::operator delete(m_block, std::align_val_t{ c_block_alignment });
}

void* FrameArena::alloc(size_t size, size_t align)
{
    ASSERT(std::has_single_bit(align) && align <= c_block_alignment);

    size_t const start = (m_offset + align - 1) & ~(align - 1);
    if (start + size > m_capacity)
    {
        FAILMSG("FrameArena out of memory: {} bytes requested, {} of {} used", size, m_offset, m_capacity);
        return nullptr;
    }

    m_offset = start + size;
    m_high_water = std::max(m_high_water, m_offset);
    return m_block + start;
}

void FrameArena::reset()
{
#ifdef _DEBUG
    std::memset(m_block, 0xCD, m_offset);
#endif
    m_offset = 0;
}
