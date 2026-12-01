#pragma once
#include <imgui.h>
#include "core/Thread.h"
#include "graphics/RenderWorld.h"

#include "SmartPtr.h"
#include "EngineCfg.h"
#include "2DRenderContext.h"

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

    void present(RenderContext& ctx);
    void render(RenderContext& ctx);

    void render_d2d(RenderContext& ctx);

    struct FrameData
    {
        bool vsync_enabled = false;
        bool recreate_swapchain = false;
        bool debug_physics_rendering = false;

        EngineCfg engine_cfg{};

        uint2 viewport_size{};
        uint2 window_size{};

        RenderWorld render_world;
        ImDrawData draw_data;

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

    std::mutex m_stage_changed_cs;
    std::condition_variable m_stage_changed_cv;

    Stage m_stage = Stage::Initialization;

    ConstantBufferRef m_global_cb;
    std::shared_ptr<Graphics::Shader> m_vertex_shader;
    std::shared_ptr<Graphics::Shader> m_pixel_shader;
};
