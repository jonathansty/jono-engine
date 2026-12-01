#pragma once

#include <vector>

struct SlotHandle
{
    u32 id;
    u16 gen;
};

template <typename T>
class SlotVector final
{
public:
    T& get(SlotHandle const& h)
    {
        ASSERT(m_generations[h.id] == h.gen);
        return m_storage[h.id];
    }

    T const& get(SlotHandle const& h) const
    {
        ASSERT(m_generations[h.id] == h.gen);
        return m_storage[h.id];
    }

    void grow(size_t size)
    {
        if (m_generations.size() < size)
        {
            m_generations.resize(size);
            m_storage.resize(size);
        }
    }

    void clear()
    {
        m_storage.clear();
        m_generations.clear();
    }

    SlotHandle push(T obj)
    {
        size_t id = m_storage.size();

        SlotHandle h{};
        auto it = std::find_if(m_storage.begin(), m_storage.end(), [](T const& rhs)
            { return rhs == nullptr; });
        if (it != m_storage.end())
        {
            size_t d = std::distance(m_storage.begin(), it);

            *it = obj;
            h.gen = m_generations[d];
            h.id = static_cast<u32>(d);
        }
        else
        {
            FAILMSG("Capacity exceeded! Ensure SlotVector is big enough to avoid mem allocs");
            m_generations.push_back(0);
            m_storage.push_back(obj);

            h.id = static_cast<u32>(id);
            h.gen = 0;
        }
        return h;
    }

    bool has(SlotHandle h) const
    {
        if (m_generations.at(h.id) == h.gen)
        {
            return m_storage.at(h.id) != nullptr;
        }
        return false;
    }

    bool erase(SlotHandle h)
    {
        if (m_generations[h.id] == h.gen)
        {
            m_storage[h.id] = nullptr;

            ++m_generations[h.id];
            return true;
        }
        ASSERT("Incorrect generation used for this handle.");
        return false;
    }

private:
    std::vector<u16> m_generations;
    std::vector<T> m_storage;
};
