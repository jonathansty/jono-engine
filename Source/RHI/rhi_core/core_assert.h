#pragma once

#include "rhi_core/core_log.h"

namespace gfx::core
{

template <typename T>
inline void chk(T result);

template <>
inline void chk(bool result)
{
    if (!result)
    {
        Log::error(LogCategory::General, "Assertion failed");
#ifndef NDEBUG
        assert(false);
#endif
        exit(-1);
    }
}

template <>
inline void chk(VkResult result)
{
    if (result != VK_SUCCESS)
    {
        Log::error(LogCategory::General, "Vulkan call failed (VkResult={} | {})", static_cast<int>(result), string_VkResult(result));
#ifndef NDEBUG
        assert(false);
#endif
        exit(-1);
    }
}
template<>
inline void chk(vk::Result result)
{
    chk((VkResult)result);
}

template<typename T>
inline T chk(vk::ResultValue<T> result)
{
    chk((VkResult)result.result);
    return result.value;
}

template<typename T>
inline T chk(vk::ResultValueType<T> result)
{
    chk((VkResult)result.result);
    return result.value;
}

} // namespace gfx::core

namespace gfx
{
using core::chk;
}
