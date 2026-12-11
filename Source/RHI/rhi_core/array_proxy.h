#pragma once

#include <cstddef>
#include <initializer_list>
#include <type_traits>
#include <utility>

namespace gfx
{

template<typename T>
class ArrayProxy
{
public:
    using value_type = T;
    using size_type = std::size_t;

    constexpr ArrayProxy() noexcept : m_data(nullptr), m_size(0) {}
    constexpr ArrayProxy(std::nullptr_t) noexcept : m_data(nullptr), m_size(0) {}
    constexpr ArrayProxy(const T* data, size_type count) noexcept : m_data(data), m_size(count) {}

    template<size_type N>
    constexpr ArrayProxy(const T (&values)[N]) noexcept
        : m_data(values)
        , m_size(N)
    {
    }

    constexpr ArrayProxy(std::initializer_list<T> values) noexcept
        : m_data(values.begin())
        , m_size(values.size())
    {
    }

    constexpr ArrayProxy(const T& value) noexcept
        : m_data(&value)
        , m_size(1)
    {
    }

    template<typename Container>
    requires requires(const Container& c) { c.data(); c.size(); }
    constexpr ArrayProxy(const Container& container) noexcept
        : m_data(container.data())
        , m_size(container.size())
    {
    }

    constexpr const T* data() const noexcept { return m_data; }
    constexpr size_type size() const noexcept { return m_size; }
    constexpr bool empty() const noexcept { return m_size == 0; }
    constexpr const T* begin() const noexcept { return m_data; }
    constexpr const T* end() const noexcept { return m_data + m_size; }
    constexpr const T& operator[](size_type index) const noexcept { return m_data[index]; }

private:
    const T* m_data;
    size_type m_size;
};

namespace detail
{
    template<typename T>
    class IsArrayProxyContainer
    {
        template<typename U>
        static auto test(int) -> decltype(std::declval<U>().data(), std::declval<U>().size(), std::true_type());
        template<typename>
        static auto test(...) -> std::false_type;
    public:
        static constexpr bool value = decltype(test<T>(0))::value;
    };
}

} // namespace gfx
