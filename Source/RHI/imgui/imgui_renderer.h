#pragma once

#include "gfx/rhi.h"

#include <mutex>

struct ImDrawData;

namespace gfx
{

// Mirrors ImGuiPushConstants in imgui.slang.
struct ImGuiPushConstants
{
    glm::vec2 scale;
    glm::vec2 translate;
};

// Draws Dear ImGui draw data with the RHI (our own replacement for imgui_impl_vulkan).
// Needs a current ImGui context during initialize() (builds and uploads the font atlas).
// Textures are bound with push descriptors, so the ImGui pipeline has no bind groups.
class ImGuiRenderer final
{
public:
    // Where imgui.slang lives when running from the repo root.
    static constexpr char const* c_default_shader_path = "Source/RHI/imgui/imgui.slang";

    // target_format: format of the image the UI is drawn into (the swapchain).
    void initialize(ColorFormat target_format, std::string_view shader_path = c_default_shader_path);
    void deinitialize();

    // Records the draw calls into an already open render pass on a target of the format given to initialize().
    // frame_index selects the per-frame vertex/index buffers; the caller must make sure the GPU has finished
    // the previous frame that used the same frame_index before calling this.
    void render(ICommandBuffer& cb, ImDrawData const* draw_data, uint32_t frame_index);

    // Makes an image usable in ImGui::Image(). The image must stay alive until deinitialize() (or until
    // unregister_texture() is called) and be in `layout` whenever the UI is drawn.
    // The returned ImTextureID is the table index + 1; nullptr is never returned.
    void* register_texture(ImageHandle const& image, ImageLayout layout = ImageLayout::ShaderReadOnlyOptimal);
    void unregister_texture(void* texture_id);

private:
    void create_font_texture();
    void ensure_buffer_size(BufferHandle& buffer, uint64_t& capacity, uint64_t required_size, BufferUsageFlags usage, std::string_view debug_name);

    // CPU writes these every frame, so each frame in flight needs its own copy.
    struct FrameBuffers
    {
        BufferHandle vertex_buffer;
        BufferHandle index_buffer;
        uint64_t vertex_capacity = 0;
        uint64_t index_capacity = 0;
    };
    std::array<FrameBuffers, g_maxFramesInFlight> m_frame_buffers;

    PipelineHandle m_pipeline;
    SamplerHandle m_sampler;
    ImageHandle m_font_image;

    struct Texture
    {
        ImageHandle image;
        ImageLayout layout = ImageLayout::ShaderReadOnlyOptimal;
    };
    // ImTextureID is the index into this table plus one (nullptr is the invalid id).
    std::mutex m_textures_mutex;
    std::vector<Texture> m_textures;
    std::vector<uint32_t> m_free_texture_indices;
};

} // namespace gfx
