#pragma once
#include "Debug/OverlayManager.h"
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

    RendererDebugTool(Renderer* owner);
    ~RendererDebugTool() override = default;

    void render_overlay() override;

    void render_3d(RenderContext& ctx) override;

private:
    void render_shader_tool();
    void render_debug_tool();

    Renderer* m_renderer = nullptr;
    bool m_show_shadow_debug = false;
    std::shared_ptr<DirectX::DX11::PrimitiveBatch<DirectX::VertexPositionColor>> m_batch;
};

} // namespace Graphics
