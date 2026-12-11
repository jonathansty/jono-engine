#include "rhi.pch.h"
#include "imgui_renderer.h"
#include "gfx/shader_cache.h"
#include "rhi_core/core_log.h"

#include <imgui.h>

// bind_index_buffer() only supports 16-bit indices.
static_assert(sizeof(ImDrawIdx) == sizeof(uint16_t), "ImGuiRenderer expects 16-bit ImDrawIdx");

namespace gfx
{

void ImGuiRenderer::initialize(ColorFormat target_format, std::string_view shader_path)
{
    ImGuiIO& io = ImGui::GetIO();
    io.BackendRendererName = "jono_rhi";
    // We pass VtxOffset to draw_indexed, so ImGui may emit more than 64k vertices with 16-bit indices.
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;

    m_pipeline = RHI::get()->create_pipeline({
        .debug_name = "ImGui",
        .vs_shader = ShaderCache::get().register_shader(shader_path, "mainVS", SLANG_STAGE_VERTEX),
        .ps_shader = ShaderCache::get().register_shader(shader_path, "mainPS", SLANG_STAGE_FRAGMENT),
        .attachments = {
            .color_formats = { target_format },
            .depth_format = ColorFormat::Undefined
        },
        .push_constants = {
            PipelinePushConstantRange{
                .stages = ShaderStageFlagBits::Vertex,
                .offset = 0,
                .size = sizeof(ImGuiPushConstants)
            }
        },
        .use_vertex_inputs = true,
        .do_depth_test = false,
        .do_depth_write = false,
        .do_face_culling = false,
        .vertex_layout = {
            .stride = sizeof(ImDrawVert),
            .attributes = {
                { .location = 0, .format = VertexFormat::Float2,     .offset = offsetof(ImDrawVert, pos) },
                { .location = 1, .format = VertexFormat::Float2,     .offset = offsetof(ImDrawVert, uv) },
                { .location = 2, .format = VertexFormat::UByte4Norm, .offset = offsetof(ImDrawVert, col) },
            }
        },
        .do_alpha_blend = true,
        .use_push_descriptors = true
    });

    m_sampler = RHI::get()->create_sampler({
        .debug_name = "ImGui sampler",
        .min_filter = SamplerFilter::Linear,
        .mag_filter = SamplerFilter::Linear,
        .address_u = SamplerAddressMode::ClampToEdge,
        .address_v = SamplerAddressMode::ClampToEdge,
        .address_w = SamplerAddressMode::ClampToEdge,
    });

    create_font_texture();
}

void ImGuiRenderer::deinitialize()
{
    auto rhi = RHI::get();

    // The registered images are owned by the caller; only the font atlas is ours.
    {
        std::lock_guard lock(m_textures_mutex);
        m_textures.clear();
        m_free_texture_indices.clear();
    }

    for (FrameBuffers& frame : m_frame_buffers)
    {
        if (frame.vertex_buffer)
            rhi->destroy(frame.vertex_buffer);
        if (frame.index_buffer)
            rhi->destroy(frame.index_buffer);
        frame = {};
    }

    if (m_font_image)
        rhi->destroy(m_font_image);
    m_font_image = nullptr;

    if (m_sampler)
        rhi->destroy(m_sampler);
    m_sampler = nullptr;

    if (m_pipeline)
        rhi->destroy(m_pipeline);
    m_pipeline = nullptr;

    if (ImGui::GetCurrentContext())
    {
        ImGuiIO& io = ImGui::GetIO();
        io.BackendRendererName = nullptr;
        io.BackendFlags &= ~ImGuiBackendFlags_RendererHasVtxOffset;
    }
}

void* ImGuiRenderer::register_texture(ImageHandle const& image, ImageLayout layout)
{
    std::lock_guard lock(m_textures_mutex);
    uint32_t index = 0;
    if (!m_free_texture_indices.empty())
    {
        index = m_free_texture_indices.back();
        m_free_texture_indices.pop_back();
        m_textures[index] = { image, layout };
    }
    else
    {
        index = static_cast<uint32_t>(m_textures.size());
        m_textures.push_back({ image, layout });
    }
    return (void*)(uintptr_t)(index + 1);
}

void ImGuiRenderer::unregister_texture(void* texture_id)
{
    std::lock_guard lock(m_textures_mutex);
    uintptr_t idx = (uintptr_t)texture_id;
    if (idx == 0 || idx > m_textures.size())
    {
        return;
    }
    m_textures[idx - 1] = {};
    m_free_texture_indices.push_back(static_cast<uint32_t>(idx - 1));
}

void ImGuiRenderer::create_font_texture()
{
    // Legacy font path: ImGui bakes the whole atlas once and we upload it once. New fonts or sizes at runtime
    // would need a re-upload (ImGui 1.89 has no ImTextureData path).
    // #TODO: Re-upload the atlas when io.Fonts changes (font scaling).
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    // Unorm, not Srgb: the atlas holds coverage in alpha (rgb is white), which must not be decoded.
    m_font_image = RHI::get()->create_image({
        .debug_name = "ImGui font atlas",
        .width = (uint32_t)width,
        .height = (uint32_t)height,
        .depth = 1,
        .format = ColorFormat::R8G8B8A8Unorm,
        .usage = ImageUsageFlagBits::Sampled | ImageUsageFlagBits::TransferDst,
    });

    // Blocks until the copy is done and leaves the image ShaderReadOnlyOptimal for fragment shader reads.
    RHI::get()->upload(m_font_image, ImageSubresourceRange{
        .aspect_mask = ImageAspectBits::Color,
        .level_count = 1,
        .layer_count = 1
    }, pixels, (uint64_t)width * height * 4);

    io.Fonts->SetTexID(register_texture(m_font_image));
}

void ImGuiRenderer::ensure_buffer_size(BufferHandle& buffer, uint64_t& capacity, uint64_t required_size, BufferUsageFlags usage, std::string_view debug_name)
{
    if (buffer && capacity >= required_size)
        return;

    auto rhi = RHI::get();
    // Safe to destroy: the caller guarantees the GPU is done with this frame slot.
    if (buffer)
        rhi->destroy(buffer);

    // Grow with some headroom so we don't reallocate every time a window opens.
    capacity = std::max<uint64_t>(required_size + required_size / 2, 64 * 1024);
    buffer = rhi->create_buffer({
        .debug_name = debug_name,
        .size = capacity,
        .usage_flags = usage,
        // Host-visible and persistently mapped: the CPU writes it directly every frame.
        .allocation_flags = BufferAllocationBits::HostAccessSequentialWrite | BufferAllocationBits::CreateMapped,
    });
}

void ImGuiRenderer::render(ICommandBuffer& cb, ImDrawData const* draw_data, uint32_t frame_index)
{
    if (!draw_data || draw_data->TotalVtxCount == 0 || draw_data->TotalIdxCount == 0)
        return;

    // Size of the target in pixels.
    const float fb_width = draw_data->DisplaySize.x * draw_data->FramebufferScale.x;
    const float fb_height = draw_data->DisplaySize.y * draw_data->FramebufferScale.y;
    if (fb_width <= 0.0f || fb_height <= 0.0f)
        return;

    assert(frame_index < m_frame_buffers.size());
    FrameBuffers& frame = m_frame_buffers[frame_index];
    auto rhi = RHI::get();

    // Copy all draw lists into one vertex and one index buffer.
    const uint64_t vertex_size = (uint64_t)draw_data->TotalVtxCount * sizeof(ImDrawVert);
    const uint64_t index_size = (uint64_t)draw_data->TotalIdxCount * sizeof(ImDrawIdx);
    ensure_buffer_size(frame.vertex_buffer, frame.vertex_capacity, vertex_size, BufferUsageBits::VertexBuffer, "ImGui vertex buffer");
    ensure_buffer_size(frame.index_buffer, frame.index_capacity, index_size, BufferUsageBits::IndexBuffer, "ImGui index buffer");

    auto* vertex_dst = static_cast<ImDrawVert*>(rhi->get_mapped_ptr(frame.vertex_buffer));
    auto* index_dst = static_cast<ImDrawIdx*>(rhi->get_mapped_ptr(frame.index_buffer));
    for (int n = 0; n < draw_data->CmdListsCount; ++n)
    {
        ImDrawList const* draw_list = draw_data->CmdLists[n];
        std::memcpy(vertex_dst, draw_list->VtxBuffer.Data, draw_list->VtxBuffer.Size * sizeof(ImDrawVert));
        std::memcpy(index_dst, draw_list->IdxBuffer.Data, draw_list->IdxBuffer.Size * sizeof(ImDrawIdx));
        vertex_dst += draw_list->VtxBuffer.Size;
        index_dst += draw_list->IdxBuffer.Size;
    }
    // Flush in case the memory isn't host-coherent. No barrier needed: host writes done before vkQueueSubmit
    // are visible to the GPU work in that submit (Vulkan spec, "Host Write Ordering Guarantees").
    rhi->flush_mapped_memory(frame.vertex_buffer, 0, vertex_size);
    rhi->flush_mapped_memory(frame.index_buffer, 0, index_size);

    // Pixel coordinates (top-left = DisplayPos) to clip space. Both are y-down in Vulkan.
    ImGuiPushConstants transform{};
    transform.scale = glm::vec2(2.0f / draw_data->DisplaySize.x, 2.0f / draw_data->DisplaySize.y);
    transform.translate = glm::vec2(-1.0f - draw_data->DisplayPos.x * transform.scale.x, -1.0f - draw_data->DisplayPos.y * transform.scale.y);

    // Texture whose descriptors are currently pushed; nullptr means "nothing pushed yet". Forces a push on the first draw.
    ImTextureID bound_texture = nullptr;
    auto setup_render_state = [&]()
    {
        bound_texture = nullptr;
        cb.bind(m_pipeline, nullptr);
        cb.bind_vertex_buffers(0, { frame.vertex_buffer }, { 0 });
        cb.bind_index_buffer(frame.index_buffer, 0);
        cb.set_viewport(0, { Viewport{ .width = fb_width, .height = fb_height, .minDepth = 0.0f, .maxDepth = 1.0f } });
        cb.set_push_constant(m_pipeline, ShaderStageFlagBits::Vertex, 0, sizeof(transform), &transform);
    };
    setup_render_state();

    const ImVec2 clip_offset = draw_data->DisplayPos;
    const ImVec2 clip_scale = draw_data->FramebufferScale;

    uint32_t global_vertex_offset = 0;
    uint32_t global_index_offset = 0;
    for (int n = 0; n < draw_data->CmdListsCount; ++n)
    {
        ImDrawList const* draw_list = draw_data->CmdLists[n];
        for (ImDrawCmd const& cmd : draw_list->CmdBuffer)
        {
            if (cmd.UserCallback)
            {
                // Special value asking the renderer to restore its own state.
                if (cmd.UserCallback == ImDrawCallback_ResetRenderState)
                    setup_render_state();
                else
                    cmd.UserCallback(draw_list, &cmd);
                continue;
            }

            // Clip rect in target pixels, clamped to the target.
            float min_x = std::max((cmd.ClipRect.x - clip_offset.x) * clip_scale.x, 0.0f);
            float min_y = std::max((cmd.ClipRect.y - clip_offset.y) * clip_scale.y, 0.0f);
            float max_x = std::min((cmd.ClipRect.z - clip_offset.x) * clip_scale.x, fb_width);
            float max_y = std::min((cmd.ClipRect.w - clip_offset.y) * clip_scale.y, fb_height);
            if (max_x <= min_x || max_y <= min_y)
                continue;

            ImTextureID texture = cmd.GetTexID();
            uintptr_t const texture_index = (uintptr_t)texture;
            Texture entry;
            {
                std::lock_guard lock(m_textures_mutex);
                if (texture_index == 0 || texture_index > m_textures.size())
                {
                    Log::warning(LogCategory::Renderer, "ImGui draw uses unknown texture id {}, skipping.", (uint64_t)texture_index);
                    continue;
                }
                entry = m_textures[texture_index - 1];
            }
            if (!entry.image)
            {
                continue;
            }
            if (texture != bound_texture)
            {
                cb.push_descriptors(m_pipeline, PushDescriptorWrite{
                    .binding = 0,
                    .type = BindGroupType::CombinedImageSampler,
                    .image = entry.image,
                    .layout = entry.layout,
                    .sampler = m_sampler
                });
                bound_texture = texture;
            }

            cb.set_scissor(0, { Rect2D{
                .x = (int32_t)min_x,
                .y = (int32_t)min_y,
                .width = (uint32_t)(max_x - min_x),
                .height = (uint32_t)(max_y - min_y)
            } });
            cb.draw_indexed(cmd.ElemCount, 1, cmd.IdxOffset + global_index_offset, cmd.VtxOffset + global_vertex_offset, 0);
        }
        global_vertex_offset += draw_list->VtxBuffer.Size;
        global_index_offset += draw_list->IdxBuffer.Size;
    }

    // Leave the scissor covering the whole target for whatever is recorded next in this pass.
    cb.set_scissor(0, { Rect2D{ .width = (uint32_t)fb_width, .height = (uint32_t)fb_height } });
}

} // namespace gfx
