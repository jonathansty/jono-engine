#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>

namespace gfx::core
{

// 64-bit FNV-1a, fed piece by piece. Unlike std::hash the result is fixed by the algorithm,
// so it is the same on every run, compiler and platform and can be stored on disk.
// Reference: http://www.isthe.com/chongo/tech/comp/fnv/
class Fnv1a64
{
public:
    void add_bytes(const void* data, size_t size)
    {
        auto const* bytes = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < size; ++i)
        {
            m_hash ^= bytes[i];
            m_hash *= prime;
        }
    }

    // Adds the length first, so "ab" + "c" and "a" + "bc" hash differently.
    void add(std::string_view text)
    {
        add_value<uint64_t>(text.size());
        add_bytes(text.data(), text.size());
    }

    // Raw bytes of a plain value. Byte order is the machine's (little-endian on every target we build).
    template<typename T>
        requires std::is_trivially_copyable_v<T>
    void add_value(T value)
    {
        add_bytes(&value, sizeof(T));
    }

    uint64_t value() const { return m_hash; }

private:
    static constexpr uint64_t offset_basis = 0xcbf29ce484222325ull;
    static constexpr uint64_t prime = 0x100000001b3ull;

    uint64_t m_hash = offset_basis;
};

} // namespace gfx::core

namespace gfx
{
using core::Fnv1a64;
}
