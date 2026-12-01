#pragma once
/*!
 * \file Types.h
 * \date 2021/03/14 19:24
 *
 * \author Jonathan Steyfkens
 *
 * \brief typedefs for commonly used types across the engine
 *
 * \note
 */

#include <cstdint>

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;
using s64 = std::int64_t;

using f32 = float;
using f64 = double;

// Default C++ types
using std::make_optional;
using std::make_shared;
using std::make_unique;
using std::optional;
using std::shared_ptr;
using std::string;
using std::unique_ptr;
using std::weak_ptr;

// Containers
using std::array;
using std::unordered_map;
using std::unordered_set;
using std::vector;

namespace Helpers
{

#if defined(WIN64)
GUID string_to_guid(std::string const& str);
std::string guid_to_string(GUID guid);
#endif

template <typename T>
void safe_release(T*& obj)
{
    if (obj != nullptr)
    {
        obj->Release();
        obj = nullptr;
    }
}

} // namespace Helpers

#define MK_COLOR(r, g, b, a) ((u32)((r & 0xFF) << 24 | (g & 0xFF) << 16 | (b & 0xFF) << 8 | a))
#define COLOR_R(c) (c & 0xFF000000)
#define COLOR_G(c) (c & 0x00FF0000)
#define COLOR_B(c) (c & 0x0000FF00)
#define COLOR_A(c) (c & 0x000000FF)

#define ENSURE_HR(result)                       \
    {                                           \
        HRESULT __COUNTER__##_result = result;  \
        assert(S_OK == (__COUNTER__##_result)); \
    }

// Enum related implementation macros

// Implements basic enum bitflag operators and the underlying operator* overload
#define ENUM_BITFLAGS(enum_type)                                                     \
    inline enum_type operator&(enum_type const& lhs, enum_type const& rhs)           \
    {                                                                                \
        using U = std::underlying_type_t<enum_type>;                                 \
        return static_cast<enum_type>(static_cast<U>(lhs) & static_cast<U>(rhs));    \
    }                                                                                \
    inline enum_type operator|(enum_type const& lhs, enum_type const& rhs)           \
    {                                                                                \
        using U = std::underlying_type_t<enum_type>;                                 \
        return static_cast<enum_type>(static_cast<U>(lhs) | static_cast<U>(rhs));    \
    }                                                                                \
    inline enum_type& operator|=(enum_type& lhs, enum_type const& rhs)               \
    {                                                                                \
        return lhs = lhs | rhs;                                                      \
    }                                                                                \
    inline enum_type operator<<(enum_type lhs, u32 rhs)                              \
    {                                                                                \
        using U = std::underlying_type_t<enum_type>;                                 \
        return static_cast<enum_type>(static_cast<U>(lhs) << rhs);                   \
    }                                                                                \
    inline enum_type operator>>(enum_type lhs, u32 rhs)                              \
    {                                                                                \
        using U = std::underlying_type_t<enum_type>;                                 \
        return static_cast<enum_type>(static_cast<U>(lhs) >> rhs);                   \
    }                                                                                \
    inline bool any(enum_type lhs)                                                   \
    {                                                                                \
        return lhs != static_cast<enum_type>(0);                                     \
    }                                                                                \
    ENUM_UNDERLYING_TYPE(enum_type)

// Implement operator* to convert the enum to it's underlying type
#define ENUM_UNDERLYING_TYPE(enum_type)                               \
    constexpr auto operator*(enum_type e) noexcept                    \
    {                                                                 \
        return static_cast<std::underlying_type<enum_type>::type>(e); \
    }
