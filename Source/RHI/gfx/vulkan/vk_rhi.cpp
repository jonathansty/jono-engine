#include "rhi.pch.h"
#include "vk_rhi.h"

#include <SDL.h>
#include <SDL_vulkan.h>

#include "gfx/rhi.h"

#include "gfx/gfx_types.h"
#include "gfx/shader_cache.h"
#include "gfx/pipeline_registry.h"
#include "rhi_core/core_helpers.h"

#include "vk_rhi_types.h"
#include "vk_swapchain.h"
#include "vk_command_buffer.h"

// Needed for vulkan dynamic dispatching for EXT
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE;

namespace gfx
{

} // namespace gfx
