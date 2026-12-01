#pragma once

#include "Span.h"

namespace Hash
{
template <class T>
inline void combine(std::size_t& seed, T const& v)
{
    std::hash<T> hasher{};
    seed ^= hasher(v) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
}

constexpr uint32_t c_prime = 0x01000193;
constexpr uint32_t c_seed = 0x811C9DC5;

inline uint32_t fnv1a(unsigned char b, uint32_t hash = c_seed)
{
    return (b ^ hash) * c_prime;
}

inline uint32_t fnv1a(void const* data, size_t num_bytes, uint32_t hash = c_seed)
{
    assert(data);
    unsigned char const* ptr = reinterpret_cast<unsigned char const*>(data);
    while (num_bytes--)
    {
        hash = (*ptr++ ^ hash) * c_prime;
    }
    return hash;
}
template <typename T>
inline uint32_t fnv1a(T const& data, uint32_t hash = c_seed)
{
    return fnv1a(reinterpret_cast<void const*>(&data), sizeof(T), hash);
}

template <typename T>
inline uint32_t fnv1a(Span<T> const& data, uint32_t hash = c_seed)
{
    if (data.empty())
        return hash;

    return fnv1a(data.data(), data.size() * sizeof(T), hash);
}

inline uint32_t fnv1a(std::string const& data, uint32_t hash = c_seed)
{
    return fnv1a(data.data(), data.size() * sizeof(data[0]), hash);
}

} // namespace Hash