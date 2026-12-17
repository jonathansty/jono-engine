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

// windows.h, the VULKAN_HPP_* configuration, vulkan.hpp and glm (shared with every engine TU).
#include "gfx/gfx_prelude.h"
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
