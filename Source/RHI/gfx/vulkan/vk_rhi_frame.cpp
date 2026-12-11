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
#include "vk_rhi_internal.h"
#include "vk_swapchain.h"
#include "vk_command_buffer.h"

namespace gfx
{

SwapchainHandle VulkanRHI::create_swapchain(SwapchainDesc const& create_info)
{
    // #TODO: Conditionally create surface for window here when we want to support multiple windows / swapchains
    return create_resource<VulkanSwapchainRHI>(create_info);
}

void VulkanRHI::destroy(SwapchainHandle const& handle)
{
    auto rhi_swapchain = cast_to<VulkanSwapchainRHI>(handle);
    rhi_swapchain->destroy();
}

void VulkanRHI::recreate_swapchain(SwapchainHandle const& handle)
{
    cast_to<VulkanSwapchainRHI>(handle)->recreate();
}

SubmitHandle VulkanRHI::submit(CommandBufferHandle in_command_buffer, SwapchainHandle in_swapchain /*= nullptr*/)
{
    auto command_buffer = cast_to<VulkanCommandBuffer>(in_command_buffer);
    auto swapchain = cast_to<VulkanSwapchainRHI>(in_swapchain);
    auto& info = command_buffer->m_info;

    assert(command_buffer);
    assert(command_buffer->m_ctx);
    assert(command_buffer->m_info);
    assert(command_buffer->m_info->is_recording);

    // If working with swapchain we transition the swapchain image to be presentable
    if (swapchain)
    {
        // transition
        ImageMemoryBarrierDesc present_barrier{
            .src_stages = PipelineStageBits::ColorAttachmentOutput,
            .src_access = AccessBits::ColorAttachmentWrite,
            .dst_stages = PipelineStageBits::BottomOfPipe,
            .dst_access = AccessBits::None,
            .old_layout = ImageLayout::ColorAttachmentOptimal,
            .new_layout = ImageLayout::PresentSrc,
            .subresource_range{.aspect_mask = ImageAspectBits::Color, .level_count = 1, .layer_count = 1},
            .image = swapchain->get_rhi_image(),
        };
        command_buffer->pipeline_barrier({}, {}, present_barrier);
    }
    command_buffer->end_command_buffer();
    assert(!command_buffer->m_info->is_recording);

    // Submit the command buffer to the graphics queue
    {
        // Without a swapchain (e.g. uploads) there is no acquire to wait on and no present waiting on us,
        // so no semaphores: completion is tracked by the fence only. Signaling the binary semaphore here
        // would leave it signaled with nobody to wait on it, making the next signal on this slot invalid.
        std::vector<vk::SemaphoreSubmitInfo> wait_semaphores;
        std::vector<vk::SemaphoreSubmitInfo> signal_semaphores;
        if (swapchain)
        {
            // Wait for the swapchain image to be acquired before writing to it
            wait_semaphores.push_back({
                .semaphore = swapchain->m_prev_acquire_semaphore,
                .stageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput
            });

            // Signal the frame slot's render-finished semaphore when the submit is complete; present waits on it.
            // It belongs to the swapchain's frame slot (not this command buffer slot) because only the slot's
            // present fence tells us when the present is done with it.
            signal_semaphores.push_back({
                .semaphore = swapchain->current_frame_sync().render_finished,
                .stageMask = vk::PipelineStageFlagBits2::eAllCommands
            });
        }

        std::vector<vk::CommandBufferSubmitInfo> command_buffer_submit_infos = {
            {
                .commandBuffer = command_buffer->get_vk_buffer()
            }
        };

        vk::SubmitInfo2 submit_info{
            .waitSemaphoreInfoCount = static_cast<uint32_t>(wait_semaphores.size()),
            .pWaitSemaphoreInfos = wait_semaphores.data(),
            .commandBufferInfoCount = (uint32_t)command_buffer_submit_infos.size(),
            .pCommandBufferInfos = command_buffer_submit_infos.data(),
            .signalSemaphoreInfoCount = static_cast<uint32_t>(signal_semaphores.size()),
            .pSignalSemaphoreInfos = signal_semaphores.data()
        };

#if GFX_LOG_SYNC
        if (swapchain)
        {
            Log::verbose(LogCategory::RHI, "[sync] submit #{}: cb slot {} ({:#x}) | wait sem {:#x} | signal sem {:#x} | fence {:#x} | image {}",
                m_submit_counter, info->idx, vk_handle_value(info->buffer), vk_handle_value(swapchain->m_prev_acquire_semaphore),
                vk_handle_value(swapchain->current_frame_sync().render_finished), vk_handle_value(info->fence), swapchain->get_current_image_index());
        }
        else
        {
            Log::verbose(LogCategory::RHI, "[sync] submit #{}: cb slot {} ({:#x}) | no semaphores | fence {:#x}",
                m_submit_counter, info->idx, vk_handle_value(info->buffer), vk_handle_value(info->fence));
        }
#endif
        // Submit the queue using the submit info & fence linked to our current command buffer.
        chk(m_gfx_queue.submit2({ submit_info }, info->fence));
        m_last_submit_handle = info->submit_handle;
    }

    m_submit_counter++;
    if (!m_submit_counter)
        m_submit_counter++;

    // Nuke out the current command buffer
    m_current_command_buffer = nullptr;

    // Present
    if (swapchain)
    {
        uint32_t image_index = swapchain->get_current_image_index();
        VulkanSwapchainRHI::FrameSync& sync = swapchain->current_frame_sync();
        assert(!sync.present_pending && "begin_frame must wait on this slot's present fence before reusing it.");

        vk::StructureChain<vk::PresentInfoKHR, vk::SwapchainPresentFenceInfoKHR> present_info{
            {
                .waitSemaphoreCount = 1,
                .pWaitSemaphores = &sync.render_finished,
                .swapchainCount = 1,
                .pSwapchains = &swapchain->get_raw(),
                .pImageIndices = &image_index
            },
            {
                .swapchainCount = 1,
                .pFences = &sync.present_fence
            }
        };
#if GFX_LOG_SYNC
        Log::verbose(LogCategory::RHI, "[sync] present: image {} | slot {} | wait sem {:#x} | present fence {:#x}",
            image_index, swapchain->m_frame_index, vk_handle_value(sync.render_finished), vk_handle_value(sync.present_fence));
#endif
        auto result = m_present_queue.presentKHR(present_info.get<vk::PresentInfoKHR>());
        if (result < vk::Result::eSuccess)
        {
            if (result == vk::Result::eErrorOutOfDateKHR)
            {
                swapchain->m_needs_update = true;
            }
            else
            {
                chk(result);
            }
        }
        // Success, suboptimal and out-of-date all still queue the present, so its fence will signal.
        sync.present_pending = true;
        swapchain->end_frame();
    }
    // The handle identifies this submit (slot + submit id); is_ready()/wait() check it against the slot's fence.
    return info->submit_handle;
}

void VulkanRHI::wait_idle()
{
    chk(m_device.waitIdle());
}

CommandBufferHandle VulkanRHI::acquire_command_buffer()
{
    // Recycle command buffers if possible
    for (uint32_t i = 0; i != MaxCommandBuffers; ++i)
    {
        uint32_t idx = (i + (m_last_submit_handle.buffer_idx + 1)) % MaxCommandBuffers;
        auto& info = m_command_buffers[idx];
        if (info.buffer == VK_NULL_HANDLE || info.is_recording)
            continue;

        vk::Result result = m_device.waitForFences({info.fence}, true, 0);
        if (result == vk::Result::eSuccess)
        {
#if GFX_LOG_SYNC
            Log::verbose(LogCategory::RHI, "[sync] recycle cb slot {} | fence {:#x} signaled, resetting", info.idx, vk_handle_value(info.fence));
#endif
            chk(info.buffer.reset());
            chk(m_device.resetFences(info.fence));
            info.buffer = nullptr;

            m_num_available_buffers++;
        }
        else if (result != vk::Result::eTimeout)
        {
            chk(result);
        }
    }

    // Acquire the new one
    assert(!m_current_command_buffer);
    m_current_command_buffer = std::make_shared<VulkanCommandBuffer>(this);
    return m_current_command_buffer;
}

void VulkanRHI::wait(SubmitHandle const handle)
{
    if (is_ready(handle))
        return;

    CommandBufferInfo const& cmd_info = m_command_buffers[handle.buffer_idx];
    chk(m_device.waitForFences({ cmd_info.fence }, true, UINT64_MAX));
}

bool VulkanRHI::is_ready(SubmitHandle const handle) const
{
    if (handle.empty())
        return true;

    CommandBufferInfo const& cmd_info = m_command_buffers[handle.buffer_idx];

    if (!cmd_info.buffer)
        return true;

    if (handle.submit_id != cmd_info.submit_handle.submit_id)
    {
        return true;
    }
    return m_device.waitForFences({ cmd_info.fence }, true, 0) == vk::Result::eSuccess;
}

VulkanRHI::CommandBufferInfo const& VulkanRHI::internal_acquire_command_buffer()
{
    CommandBufferInfo* current = nullptr;
    for (uint32_t i = 0; i < m_command_buffers.size(); ++i)
    {
        CommandBufferInfo& cmd_info = m_command_buffers[i];
        if (cmd_info.buffer == nullptr)
        {
            current = &cmd_info;
            break;
        }
    }
    assert(current);

    assert(m_num_available_buffers);
    assert(current->allocated != VK_NULL_HANDLE);

    current->submit_handle.submit_id = m_submit_counter;
    m_num_available_buffers--;

    current->buffer = current->allocated;
    current->is_recording = true;

    chk(current->buffer.begin({ .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit }));

#if GFX_LOG_SYNC
    Log::verbose(LogCategory::RHI, "[sync] acquire cb slot {} | free slots {}", current->idx, m_num_available_buffers);
#endif
    return *current;
}

} // namespace gfx
