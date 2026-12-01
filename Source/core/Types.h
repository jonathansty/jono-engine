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

using u8 = unsigned __int8;
using u16 = unsigned __int16;
using u32 = unsigned __int32;
using u64 = unsigned __int64;

using s8 = __int8;
using s16 = __int16;
using s32 = __int32;
using s64 = __int64;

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

// LEGACY - Unicode defs for svg parsing
#ifdef _UNICODE
#define tstring std::wstring
#define tstringstream std::wstringstream
#else
#define tstring std::string
#define tstringstream std::stringstream
#endif

namespace Helpers
{

GUID string_to_guid(std::string const& str);
std::string guid_to_string(GUID guid);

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
#define ENUM_BITFLAGS(enum_type)                                            \
    inline enum_type operator&(enum_type const& lhs, enum_type const& rhs)  \
    {                                                                       \
        return static_cast<enum_type>((uint32_t)(lhs) & (uint32_t)(rhs));   \
    }                                                                       \
    inline enum_type operator|(enum_type const& lhs, enum_type const& rhs)  \
    {                                                                       \
        return static_cast<enum_type>((uint32_t)lhs | (uint32_t)rhs);       \
    }                                                                       \
    inline enum_type& operator|=(enum_type& lhs, enum_type const& rhs)      \
    {                                                                       \
        return lhs = static_cast<enum_type>((uint32_t)lhs | (uint32_t)rhs); \
    }                                                                       \
    inline enum_type operator<<(enum_type lhs, uint32_t rhs)                \
    {                                                                       \
        return static_cast<enum_type>((uint32_t)lhs << (uint32_t)rhs);      \
    }                                                                       \
    inline enum_type operator>>(enum_type lhs, uint32_t rhs)                \
    {                                                                       \
        return static_cast<enum_type>((uint32_t)lhs >> (uint32_t)rhs);      \
    }                                                                       \
    inline bool any(enum_type lhs)                                          \
    {                                                                       \
        return lhs != (enum_type)0;                                         \
    }                                                                       \
    ENUM_UNDERLYING_TYPE(enum_type)

// Implement operator* to convert the enum to it's underlying type
#define ENUM_UNDERLYING_TYPE(enum_type)                               \
    constexpr auto operator*(enum_type e) noexcept                    \
    {                                                                 \
        return static_cast<std::underlying_type<enum_type>::type>(e); \
    }
