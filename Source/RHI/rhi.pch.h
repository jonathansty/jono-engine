#pragma once

// STL
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <print>
#include <queue>
#include <random>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#endif

// Vulkan - defines must come before vulkan.hpp
#define VULKAN_HPP_NO_STRUCT_CONSTRUCTORS
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#define VULKAN_HPP_NO_EXCEPTIONS 1
#include <vulkan/vulkan.hpp>
#include <vulkan/vk_enum_string_helper.h>
#include <vma/vk_mem_alloc.h>

#if defined(_WIN32)
#include <vulkan/vulkan_win32.h>
#endif

// Slang
#include <slang/slang.h>
#include <slang/slang-com-ptr.h>

#include <glm/glm.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

// RHI-internal helpers (namespace gfx::core)
#include "rhi_core/core_log.h"
#include "rhi_core/core_assert.h"
#include "rhi_core/core_helpers.h"
