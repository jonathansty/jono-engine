// RhiSmoke: minimal end-to-end check of the RHI (SDL window, swapchain, multi-attachment pass, push descriptors).
// Run from the repo root: build/bin/RhiSmoke/Debug/RhiSmoke.exe [--frames N]

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Must match the RHI library's settings: the public headers sit on top of vulkan.hpp.
#define VULKAN_HPP_NO_STRUCT_CONSTRUCTORS
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#define VULKAN_HPP_NO_EXCEPTIONS 1
#include <vulkan/vulkan.hpp>

#include <glm/glm.hpp>

#include <slang/slang.h>
#include <slang/slang-com-ptr.h>

#include <SDL.h>
#include <SDL_vulkan.h>

#include "gfx/rhi.h"
#include "gfx/pipeline_registry.h"
#include "gfx/shader_cache.h"
#include "imgui/imgui_renderer.h"

#include <imgui.h>
#include <backends/imgui_impl_sdl.h>

namespace
{

constexpr int c_default_width = 1280;
constexpr int c_default_height = 720;

struct SmokeParams
{
    float tint[4];
};

struct Options
{
    // 0 means run until the window is closed.
    uint32_t max_frames = 0;
};

Options parse_options(int argc, char** argv)
{
    Options options;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
        {
            options.max_frames = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        }
    }
    return options;
}

// Finds a shader relative to the working directory (repo root) or next to the exe (copied by premake).
std::string find_shader_path(std::string const& repo_relative_path)
{
    std::filesystem::path const file_name = std::filesystem::path(repo_relative_path).filename();
    std::vector<std::filesystem::path> candidates{ repo_relative_path, file_name };
    if (char* base = SDL_GetBasePath())
    {
        candidates.push_back(std::filesystem::path(base) / file_name);
        SDL_free(base);
    }
    for (auto const& candidate : candidates)
    {
        if (std::filesystem::exists(candidate))
        {
            return candidate.generic_string();
        }
    }
    return candidates.front().generic_string();
}

// Window drawable size in pixels, which is what the swapchain extent follows.
void get_drawable_size(SDL_Window* window, uint32_t& width, uint32_t& height)
{
    int w = 0;
    int h = 0;
    SDL_Vulkan_GetDrawableSize(window, &w, &h);
    width = static_cast<uint32_t>(w > 0 ? w : 0);
    height = static_cast<uint32_t>(h > 0 ? h : 0);
}

} // namespace

int main(int argc, char** argv)
{
    Options const options = parse_options(argc, argv);

    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* sdl_window = SDL_CreateWindow("RhiSmoke", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        c_default_width, c_default_height, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);
    if (!sdl_window)
    {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    int exit_code = 0;
    {
        gfx::NativeWindow native_window{ sdl_window };

        gfx::RHI* rhi = gfx::RHI::get();
        rhi->initialize(native_window);

        // After the RHI: the shader cache asks the device whether descriptor heaps are enabled.
        gfx::ShaderCache::get().init();
        gfx::PipelineRegistry::get().init();

        // window = nullptr: the swapchain uses the surface the RHI made for the main window.
        gfx::SwapchainHandle swapchain = rhi->create_swapchain({ .window = nullptr, .enable_vsync = true });

        std::string const shader_path = find_shader_path("Source/tools/RhiSmoke/smoke.slang");
        gfx::ShaderHandle const vs = gfx::ShaderCache::get().register_shader(shader_path, "vs_main", SLANG_STAGE_VERTEX);
        gfx::ShaderHandle const ps = gfx::ShaderCache::get().register_shader(shader_path, "ps_main", SLANG_STAGE_FRAGMENT);

        gfx::PipelineHandle pipeline = rhi->create_pipeline({
            .debug_name = "RhiSmoke Triangle",
            .vs_shader = vs,
            .ps_shader = ps,
            .attachments = { .color_formats = { swapchain->get_color_format() } },
            .use_vertex_inputs = false,
            .do_depth_test = false,
            .do_depth_write = false,
            .do_face_culling = false,
            .use_push_descriptors = true
        });

        if (!pipeline || !pipeline->is_valid())
        {
            std::fprintf(stderr, "RhiSmoke: pipeline is not valid (shader '%s' failed to compile?)\n", shader_path.c_str());
            exit_code = 1;
        }

        // One mapped constant buffer per frame in flight, so the CPU never writes one the GPU is still reading.
        std::vector<gfx::BufferHandle> params_buffers;
        for (uint32_t i = 0; i < g_maxFramesInFlight; ++i)
        {
            params_buffers.push_back(rhi->create_buffer({
                .debug_name = "RhiSmoke Params",
                .size = sizeof(SmokeParams),
                .usage_flags = gfx::BufferUsageBits::UniformBuffer,
                .allocation_flags = gfx::BufferAllocationBits::HostAccessSequentialWrite | gfx::BufferAllocationBits::CreateMapped
            }));
        }

        // ImGui: context, SDL platform backend, then the RHI renderer (which builds the font atlas).
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui_ImplSDL2_InitForVulkan(sdl_window);
        gfx::ImGuiRenderer imgui_renderer;
        imgui_renderer.initialize(swapchain->get_color_format(), find_shader_path(gfx::ImGuiRenderer::c_default_shader_path));

        uint64_t const start_ticks = SDL_GetTicks64();
        uint32_t frame_index = 0;
        bool is_running = (exit_code == 0);

        while (is_running)
        {
            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                ImGui_ImplSDL2_ProcessEvent(&event);
                if (event.type == SDL_QUIT)
                {
                    is_running = false;
                }
            }
            if (!is_running)
            {
                break;
            }

            // Minimised: the drawable is 0x0 and no swapchain can be made for it.
            uint32_t drawable_width = 0;
            uint32_t drawable_height = 0;
            get_drawable_size(sdl_window, drawable_width, drawable_height);
            if (drawable_width == 0 || drawable_height == 0)
            {
                SDL_Delay(16);
                continue;
            }

            // Resize (or an out of date swapchain from the last present): rebuild before acquiring.
            if (swapchain->requires_update() || swapchain->get_width() != drawable_width || swapchain->get_height() != drawable_height)
            {
                rhi->wait_idle();
                rhi->recreate_swapchain(swapchain);
                continue;
            }

            swapchain->begin_frame();
            if (swapchain->requires_update())
            {
                // Acquire reported out of date: nothing was acquired, rebuild on the next iteration.
                continue;
            }

            float const time = static_cast<float>(SDL_GetTicks64() - start_ticks) / 1000.0f;

            SmokeParams const params{ { 0.6f + 0.4f * std::sin(time * 2.0f), 0.6f + 0.4f * std::sin(time * 2.0f + 2.1f), 0.6f + 0.4f * std::sin(time * 2.0f + 4.2f), 1.0f } };
            gfx::BufferHandle const& params_buffer = params_buffers[frame_index % g_maxFramesInFlight];
            std::memcpy(rhi->get_mapped_ptr(params_buffer), &params, sizeof(params));

            gfx::CommandBufferHandle cb = rhi->acquire_command_buffer();
            gfx::ImageHandle const& backbuffer = swapchain->get_rhi_image();

            // The pass doesn't transition the swapchain image itself.
            cb->pipeline_barrier({}, {}, gfx::ImageMemoryBarrierDesc{
                .src_stages = gfx::PipelineStageBits::ColorAttachmentOutput,
                .src_access = gfx::AccessBits::None,
                .dst_stages = gfx::PipelineStageBits::ColorAttachmentOutput,
                .dst_access = gfx::AccessBits::ColorAttachmentWrite,
                .old_layout = gfx::ImageLayout::Undefined,
                .new_layout = gfx::ImageLayout::ColorAttachmentOptimal,
                .subresource_range = { .aspect_mask = gfx::ImageAspectBits::Color, .level_count = 1, .layer_count = 1 },
                .image = backbuffer
            });

            gfx::RenderingAttachment color_attachment{
                .image = backbuffer,
                .load_op = gfx::LoadOp::Clear,
                .store_op = gfx::StoreOp::Store,
                .clear = { .color = { 0.1f + 0.1f * std::sin(time), 0.1f + 0.1f * std::sin(time * 0.7f + 1.0f), 0.2f + 0.1f * std::sin(time * 1.3f + 2.0f), 1.0f } }
            };

            cb->begin_render_pass({
                .width = backbuffer->get_width(),
                .height = backbuffer->get_height(),
                .color_attachments = { color_attachment }
            });
            cb->set_viewport(0, gfx::Viewport{ .width = static_cast<float>(backbuffer->get_width()), .height = static_cast<float>(backbuffer->get_height()), .minDepth = 0.0f, .maxDepth = 1.0f });
            cb->set_scissor(0, gfx::Rect2D{ .width = backbuffer->get_width(), .height = backbuffer->get_height() });

            cb->bind(pipeline, nullptr);
            cb->push_descriptors(pipeline, gfx::PushDescriptorWrite{
                .binding = 0,
                .type = gfx::BindGroupType::UniformBuffer,
                .buffer = params_buffer
            });
            cb->draw(3, 1, 0, 0);

            // UI on top of the triangle, in the same pass.
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            ImGui::ShowDemoWindow();
            ImGui::Render();
            imgui_renderer.render(*cb, ImGui::GetDrawData(), frame_index % g_maxFramesInFlight);

            cb->end_render_pass();

            // Transitions the image to present, submits and presents.
            rhi->submit(cb, swapchain);

            ++frame_index;
            if (options.max_frames != 0 && frame_index >= options.max_frames)
            {
                is_running = false;
            }
        }

        // Shutdown: the GPU first, then everything that owns GPU objects, the RHI last.
        rhi->wait_idle();

        imgui_renderer.deinitialize();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();

        for (gfx::BufferHandle const& buffer : params_buffers)
        {
            rhi->destroy(buffer);
        }
        params_buffers.clear();
        if (pipeline)
        {
            rhi->destroy(pipeline);
        }
        pipeline.reset();
        rhi->destroy(swapchain);
        swapchain.reset();

        gfx::PipelineRegistry::get().deinit();
        gfx::ShaderCache::get().deinit();

        rhi->deinitialize();
        gfx::g_RHI.reset();
    }

    SDL_DestroyWindow(sdl_window);
    SDL_Quit();
    return exit_code;
}
