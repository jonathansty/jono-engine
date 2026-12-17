#pragma once

// Everything the public gfx headers (rhi.h, gfx_flags.h, gfx_types.h) need before they can be parsed.
//
// The VULKAN_HPP_* configuration lives here and nowhere else: vulkan.hpp changes struct constructors and the
// default dispatcher depending on these macros, so every translation unit that sees a vk:: type (RHI and engine)
// must include vulkan.hpp with identical settings, or the program breaks the one-definition rule.

#include <cstdint>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#define VULKAN_HPP_NO_STRUCT_CONSTRUCTORS
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#define VULKAN_HPP_NO_EXCEPTIONS 1
#include <vulkan/vulkan.hpp>

#include <glm/glm.hpp>
