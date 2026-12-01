#pragma once

#include "Types.h"
#include <string>
#ifdef WIN64
#include <combaseapi.h>
#endif

template <typename T>
class Identifier;

template <typename T>
bool operator==(Identifier<T> const& lhs, Identifier<T> const& rhs);

template <typename T>
class Identifier
{
public:
    Identifier(T v)
      : m_hash(v)
#ifdef _DEBUG
      , m_debug("")
#endif
    {
    }

    Identifier() = default;

    explicit Identifier(std::string const& id)
      : m_hash(static_cast<T>(std::hash<std::string>{}(id)))
#ifdef _DEBUG
      , m_debug(id)
#endif
    {
    }

    Identifier(char const* id)
      : m_hash(static_cast<T>(std::hash<std::string>{}(id)))
#ifdef _DEBUG
      , m_debug(id)
#endif
    {
    }

    ~Identifier() = default;

    Identifier(Identifier const&) = default;
    Identifier& operator=(Identifier const&) = default;

    static Identifier<T> create_guid();

    T get_hash() const { return m_hash; }

    std::string const& get_debug_name() const
    {
#ifdef _DEBUG
        return m_debug;
#else
        static std::string const c_empty;
        return c_empty;
#endif
    }

private:
    T m_hash{};

#ifdef _DEBUG
    std::string m_debug;
#endif

    friend struct std::hash<Identifier<T>>;

    template <typename Type>
    friend bool operator==(Identifier<Type> const& lhs, Identifier<Type> const& rhs);
};

template <typename T>
Identifier<T> Identifier<T>::create_guid()
{
#if defined(WIN64)
    GUID g;
    ::CoCreateGuid(&g);
    return Identifier<T>(Helpers::guid_to_string(g));
#else
    static_assert(false, "Undefined");
#endif
}

template <typename Type>
bool operator==(Identifier<Type> const& lhs, Identifier<Type> const& rhs)
{
    return lhs.m_hash == rhs.m_hash;
}

namespace std
{
template <typename T>
struct hash<Identifier<T>>
{
    std::size_t operator()(Identifier<T> const& s) const noexcept
    {
        return s.m_hash;
    }
};
} // namespace std

using Identifier32 = Identifier<uint32_t>;
using Identifier64 = Identifier<uint64_t>;