#pragma once
#include "Debug/OverlayManager.h"
#include "graphics/RenderFrame.h"
#include <DirectXTK/PrimitiveBatch.h>
#include <DirectXTK/VertexTypes.h>

struct ID3D11DeviceContext;

namespace Graphics
{

class Renderer;

class RendererDebugTool final : public DebugOverlay
{
public:
    static bool s_force_all_visible;

    // Main thread (ImGui); copied into each RenderFrame
    static ShadowBiasSettings s_shadow_bias;

    RendererDebugTool(Renderer* owner);
    ~RendererDebugTool() override = default;

    void render_overlay() override;

    // Graphics thread: draws from the renderer's current RenderFrame, never from the live RenderWorld
    void render_3d(RenderContext& ctx) override;

    // Main thread (ImGui checkbox); copied into each RenderFrame
    bool get_show_shadow_debug() const { return m_show_shadow_debug; }

private:
    void render_shader_tool();
    void render_debug_tool();

    Renderer* m_renderer = nullptr;
    bool m_show_shadow_debug = false;

    // 0: game camera | 1: debug camera. Main thread; selects RenderWorld::set_active_camera.
    u32 m_active_cam = 0;
    std::shared_ptr<DirectX::DX11::PrimitiveBatch<DirectX::VertexPositionColor>> m_batch;
};

} // namespace Graphics
