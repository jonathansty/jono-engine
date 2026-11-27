#pragma once

template <typename T>
class Span
{
public:
    Span(std::initializer_list<T> data)
      : m_data(data.begin())
      , m_length(data.size())
    {
    }

    // Array conversions
    template <size_t N>
    Span(std::array<T, N>& v)
      : m_data(v.data())
      , m_length(v.size())
    {
    }

    template <size_t N>
    Span(T (&obj)[N])
      : m_data(obj)
      , m_length(N)
    {
    }

    Span(std::vector<T>& v)
      : m_data(v.data())
      , m_length(v.size())
    {
    }

    Span(T* data, size_t length)
      : m_data(data)
      , m_length(length)
    {
    }

    T* begin()
    {
        return m_data;
    }

    T* end()
    {
        return m_data + m_length;
    }

    T const* begin() const
    {
        return m_data;
    }

    T const* end() const
    {
        return m_data + m_length;
    }

    T* data()
    {
        return const_cast<T*>(m_data);
    }

    T const* data() const
    {
        return m_data;
    }

    T& operator[](size_t idx)
    {
        ASSERT(idx < m_length);
        // C++ Why?? Initializer list is sadgers :(
        return const_cast<T&>(m_data[idx]);
    }

    template <std::enable_if<std::is_const<T>::value>>
    T const& operator[](size_t idx) const
    {
        ASSERT(idx < m_length);
        return m_data[idx];
    }

    size_t size() const { return m_length; }

private:
    T const* m_data = nullptr;
    size_t m_length = 0;
};
