#pragma once

template <typename ObjectType>
class RefCounter
{
public:
    RefCounter(ObjectType* obj)
      : m_ptr(obj)
      , m_ref_count(0)
    {
    }

    ~RefCounter()
    {
        ASSERT(m_ref_count == 0);
        m_ptr = nullptr;
    }

    void add_ref()
    {
        ++m_ref_count;
    }

    void dec_ref()
    {
        ASSERT(m_ref_count);
        --m_ref_count;
    }

    u64 get_ref_count() const { return m_ref_count; }
    ObjectType* get_ptr() const { return m_ptr; }

private:
    ObjectType* m_ptr = nullptr;
    std::atomic<u64> m_ref_count = 0;
};

template <typename ObjectType>
class SharedPtr final
{
public:
    SharedPtr() = default;

    SharedPtr(ObjectType* obj)
      : m_ptr(obj)
      , m_counter(new RefCounter<ObjectType>(obj))
    {
        m_counter->add_ref();
    }

    SharedPtr(RefCounter<ObjectType>& counter)
      : m_ptr(counter.get_ptr())
      , m_counter(&counter)
    {
        m_counter->add_ref();
    }

    SharedPtr(SharedPtr<ObjectType> const& rhs)
      : m_ptr(rhs.m_ptr)
      , m_counter(rhs.m_counter)
    {
        if (m_counter)
        {
            m_counter->add_ref();
        }
    }

    SharedPtr<ObjectType> const& operator=(SharedPtr<ObjectType> const& rhs)
    {
        m_ptr = rhs.m_ptr;
        m_counter = rhs.m_counter;
        if (m_counter)
        {
            m_counter->add_ref();
        }
        return *this;
    }

    ~SharedPtr()
    {
        if (is_valid())
        {
            m_counter->dec_ref();
            if (m_counter->get_ref_count() == 0)
            {
                delete m_counter;
                m_counter = nullptr;

                delete m_ptr;
                m_ptr = nullptr;
            }
        }
    }

    bool is_valid() const { return m_ptr != nullptr; }

    ObjectType* operator->() { return m_ptr; }

    ObjectType const* operator->() const { return m_ptr; }

    ObjectType* get() { return m_ptr; }
    ObjectType const* get() const { return m_ptr; }

    ObjectType& operator*()
    {
        ASSERT(m_ptr);
        return *m_ptr;
    }
    ObjectType const& operator*() const
    {
        ASSERT(m_ptr);
        return *m_ptr;
    }

    size_t use_count() const { return m_counter->get_ref_count(); }

private:
    ObjectType* m_ptr = nullptr;
    RefCounter<ObjectType>* m_counter = nullptr;
};

template <typename ObjectType>
class WeakPtr
{
public:
    WeakPtr(SharedPtr<ObjectType> const& data)
      : m_counter(data)
    {
    }

    ~WeakPtr() = default;

    SharedPtr<ObjectType> lock()
    {
        if (m_counter && m_counter->get_ref_count() > 0)
        {
            return SharedPtr(m_counter->get_ptr());
        }
        return {};
    }

private:
    ObjectType* m_ptr = nullptr;
    RefCounter<ObjectType>* m_counter = nullptr;
};