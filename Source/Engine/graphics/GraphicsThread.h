#pragma once
#include <imgui.h>
#include "core/Thread.h"
#include "graphics/RenderWorld.h"
#include "core/FrameArena.h"

#include "SmartPtr.h"
#include "EngineCfg.h"

struct RenderFrame;

namespace Graphics
{
class Renderer;
class GpuDevice;
struct RenderContext;
class RendererDebugTool;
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
        Initialization, // Before the first frame. The GpuDevice is created by the main thread (GameEngine::startup)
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

    // present() is GpuDevice::end_frame (submit + present); render() records the frame's passes into ctx.cmd.
    void present(Graphics::GpuDevice& device, RenderFrame const& frame);
    void render(Graphics::RenderContext& ctx, RenderFrame& frame);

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

    std::array<FrameSlot, c_frames_in_flight> m_frame_slots;
    u64 m_frame_index = 0;

    // Frame the graphics thread renders next. Written by sync() before m_signal_main_to_graphics is released.
    RenderFrame* m_render_frame = nullptr;

    std::mutex m_stage_changed_cs;
    std::condition_variable m_stage_changed_cv;

    Stage m_stage = Stage::Initialization;
};
