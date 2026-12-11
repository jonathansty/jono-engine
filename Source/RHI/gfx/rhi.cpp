#include "rhi.pch.h"
#include "rhi.h"

#if GFX_API == GFX_API_VULKAN
#include "vulkan/vk_rhi.h"
#endif

namespace gfx
{

std::shared_ptr<RHI> g_RHI = nullptr;

std::shared_ptr<RHI> create_rhi()
{
#if GFX_API == GFX_API_VULKAN
	return std::make_shared<gfx::VulkanRHI>();
#else
    return nullptr;
#endif
}

RHI* RHI::get()
{
    if (!g_RHI) g_RHI = create_rhi();
    return g_RHI.get();
}

}
