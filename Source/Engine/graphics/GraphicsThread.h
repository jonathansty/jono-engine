#pragma once
#include <imgui.h>
#include "core/Thread.h"
#include "graphics/RenderWorld.h"
#include "core/FrameArena.h"

#include "SmartPtr.h"
#include "EngineCfg.h"
#include "2DRenderContext.h"

struct RenderFrame;

namespace Graphics
{
class Renderer;
class RendererDebugTool;
class D2DRenderContext;
class Shader;
} // namespace Graphics

class GraphicsThread final : public Threading::Thread
{
    friend class Graphics::Renderer;
    friend class Graphics::RendererDebugTool;

public:
    GraphicsThread();
    ~GraphicsThread() override = default;

    enum class Stage
    {
        Initialization, // During this stage all D3D objects are being setup
        Running, // During this stage we are processing frames and running the game
        Cleanup, // During this stage we are doing cleanup
        Terminated
    };

    void wait_for_stage(Stage stage);
    void change_stage(Stage target_stage);

    void run() override;

    void sync();

private:
    void do_cleanup();
    void do_frame();

    void present(RenderContext& ctx, RenderFrame const& frame);
    void render(RenderContext& ctx, RenderFrame& frame);

    void render_d2d(RenderContext& ctx);

    // Number of frames the main thread can build ahead of the graphics thread. The main/graphics handshake
    // (m_signal_main_to_graphics / m_signal_graphics_to_main) is a pair of binary semaphores, so it only supports 1:
    // raising this also needs a counting handshake, or a slot could be reused while its frame is still being rendered.
    static constexpr u32 c_frames_in_flight = 1;

    // Everything one frame in flight owns. A slot is filled by sync() on the main thread and read by the graphics thread;
    // it becomes free again once the graphics thread has signalled that frame done.
    struct FrameSlot
    {
        // Backing memory for the RenderFrame and everything it points to
        FrameArena arena;
        RenderFrame* frame = nullptr;

        // Keeps objects removed from the RenderWorld (instances -> models, ...) alive while a frame built before the
        // removal may still point at them. Released when the slot is reused.
        std::vector<std::shared_ptr<void>> deferred_releases;

        // Clone of the main thread's ImGui draw data for the main viewport
        ImDrawData draw_data;
    };

    // Builds the RenderFrame for the next frame into the slot's arena. Main thread.
    RenderFrame* build_frame(FrameSlot& slot);

    // Clones the main viewport's ImGui draw data into dst. Returns false if there is nothing to draw.
    static bool clone_imgui_draw_data(ImDrawData& dst);
    static void release_imgui_draw_data(ImDrawData& data);

    struct FrameData
    {
        struct Render2DData
        {
#if FEATURE_D2D
            std::vector<Graphics::DrawCmd> draw_commands;
#endif
            u32 total_vertices = 0;
            u32 total_indices = 0;

            u32 current_vertices = 0;
            u32 current_indices = 0;

            GraphicsResourceHandle vertex_buffer;
            GraphicsResourceHandle index_buffer;
            ComPtr<ID3D11InputLayout> input_layout;

            ConstantBufferRef global_cb;

            float4x4 projection_matrix;
        };
        Render2DData render_2d_data;
    };

    FrameData m_frame_data;

    std::array<FrameSlot, c_frames_in_flight> m_frame_slots;
    u64 m_frame_index = 0;

    // Frame the graphics thread renders next. Written by sync() before m_signal_main_to_graphics is released.
    RenderFrame* m_render_frame = nullptr;

    std::mutex m_stage_changed_cs;
    std::condition_variable m_stage_changed_cv;

    Stage m_stage = Stage::Initialization;

    ConstantBufferRef m_global_cb;
    std::shared_ptr<Graphics::Shader> m_vertex_shader;
    std::shared_ptr<Graphics::Shader> m_pixel_shader;
};
