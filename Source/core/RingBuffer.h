#pragma once

template <typename T, size_t Size>
class RingBuffer
{
public:
    using SelfType = RingBuffer<T, Size>;
    RingBuffer()
      : m_start(0)
      , m_end(0)
      , m_data()
    {
    }

    ~RingBuffer() = default;

    void push(T val)
    {
        // Copy the value to the end value
        m_data[m_end] = val;

        // Update our variables. If end runs over start we move start and overwrite the data
        m_end = (m_end + 1) % Size;
        if (m_end == m_start)
        {
            m_start = (m_start + 1) % Size;
        }
    }

    void clear()
    {
        m_start = 0;
        m_end = 0;
    }

    bool empty() const { return m_start == m_end; }

    struct Iterator
    {
        using iterator_category = std::forward_iterator_tag;
        using difference_type = std::atomic_ptrdiff_t;
        using value_type = T;
        using pointer = T const*;
        using reference = T&;

        Iterator(RingBuffer<T, Size> const* owner, size_t idx)
          : m_idx(idx)
          , m_owner(owner)
        {
        }

        Iterator& operator++()
        {
            m_idx = (m_idx + 1) % Size;
            return *this;
        }

        Iterator operator++(int)
        {
            Iterator tmp = *this;
            ++(*this);
            return tmp;
        }

        pointer operator->()
        {
            return &m_owner->m_data[m_idx];
        }

        pointer operator*()
        {
            return &m_owner->m_data[m_idx];
        }

        friend bool operator==(Iterator const& lhs, Iterator const& rhs) { return lhs.m_idx == rhs.m_idx; }
        friend bool operator!=(Iterator const& lhs, Iterator const& rhs) { return lhs.m_idx != rhs.m_idx; }

    private:
        size_t m_idx = 0;
        RingBuffer<T, Size> const* m_owner = nullptr;
    };

    Iterator begin() const { return Iterator(this, m_start); }
    Iterator end() const { return Iterator(this, m_end); }

private:
    size_t m_start = 0;
    size_t m_end = 0;
    std::array<T, Size> m_data;
};
