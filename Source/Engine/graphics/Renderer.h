#pragma once

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

struct SDL_Window;

#include "Graphics.h"
#include "ConstantBuffer.h"
#include "StructuredBuffer.h"
#include "EngineCfg.h"
#include "GameSettings.h"

#include "DirectXTK/CommonStates.h"
#include "DirectXTK/Effects.h"
#include "DirectXTK/VertexTypes.h"

#include "Debug/OverlayManager.h"
#include "core/Math.h"
#include <DirectXColors.h>
#include <DirectXCollision.h>

#include <array>
#include <atomic>
#include <mutex>
#include <optional>

#include "Visibility.h"
#include "RendererDebug.h"

#include "shaders/CommonShared.h"

#if FEATURE_D2D
#include "2DRenderContext.h"
#endif

#include "Graphics/RenderInterface.h"
#include "Graphics/VertexLayout.h"

#include "core/TextureResource.h"
#include "core/ModelResource.h"

class RenderWorld;
class RenderWorldCamera;
class Material;
class MaterialInstance;
using ShaderConstRef = std::shared_ptr<class Shader>;

namespace Cli
{
using CommandLine = std::vector<std::string>;
}

namespace Graphics
{

using FrustumCorners = Math::FrustumCorners;

enum class RenderPass
{
    ZPrePass,
    Opaque,
    ShadowCSM0,
    ShadowCSM1,
    ShadowCSM2,
    ShadowCSM3,
    ObjectId,
    OutlineCoverage, // Selected object, no depth test: where the object is on screen (shows through walls)
    OutlineVisible,  // Selected object, tested against scene depth: the parts that are not occluded
    Post
};

inline bool is_shadow_pass(RenderPass pass)
{
    return pass >= RenderPass::ShadowCSM0 && pass <= RenderPass::ShadowCSM3;
}

inline bool is_outline_pass(RenderPass pass)
{
    return pass == RenderPass::OutlineCoverage || pass == RenderPass::OutlineVisible;
}

inline std::string render_pass_to_string(RenderPass pass)
{
    switch (pass)
    {
        case RenderPass::ZPrePass:
            return "ZPrePass";
        case RenderPass::Opaque:
            return "Opaque";
        case RenderPass::Post:
            return "Post";
        case RenderPass::ShadowCSM0:
            return "ShadowCSM0";
        case RenderPass::ShadowCSM1:
            return "ShadowCSM1";
        case RenderPass::ShadowCSM2:
            return "ShadowCSM2";
        case RenderPass::ShadowCSM3:
            return "ShadowCSM3";
        case RenderPass::ObjectId:
            return "ObjectId";
        case RenderPass::OutlineCoverage:
            return "OutlineCoverage";
        case RenderPass::OutlineVisible:
            return "OutlineVisible";
        default:
            return "Invalid";
    }
}

struct ViewParams
{
    float4x4 view;
    float4x4 proj;
    float3 view_position;
    float3 view_direction;
    Viewport viewport;
    RenderPass pass;
    bool reverse_z = true;
};

struct alignas(16) AmbientInfo
{
    float4 ambient;
};

struct alignas(16) ViewportCB
{
    float vp_half_width;
    float vp_half_height;
    float vp_top_x;
    float vp_top_y;
    float vp_min_depth;
    float vp_max_depth;
    float pad[2];
};

struct alignas(16) GlobalCB
{
    float4x4 view;
    float4x4 inv_view;
    float4x4 proj;
    float4x4 inv_proj;
    float4x4 inv_view_projection;

    float4 view_direction;
    float4 view_pos;

    ViewportCB vp;
    AmbientInfo ambient;
    DirectionalLightInfo lights[MAX_DIRECTIONAL_LIGHTS];

    u32 num_directional_lights;
    u32 num_lights; // local lights
    u32 num_tiles_x;
    float padding;
};

struct alignas(16) DebugCB
{
    u32 visualize_mode;
    uint8_t pad[12];
};

struct alignas(16) PostCB
{
    f32 viewport_width;
    f32 viewport_height;
    f32 padding[2];
};

// Mirrors `ModelConstants` in CommonScene.hlsl. Keep the field order and padding in sync.
struct alignas(16) ModelCB
{
    float4x4 world;
    float4x4 wv;
    float4x4 wvp;

    // g_ObjectId: written by the object id pass (RenderPass::ObjectId). Starts a new 16-byte register.
    u32 object_id;
    u32 pad[3];
};
static_assert(sizeof(ModelCB) == 3 * 64 + 16, "ModelCB must match the HLSL ModelConstants layout");

// Mirrors `OutlineConstants` in Outline.hlsl. Keep the field order and padding in sync.
struct alignas(16) OutlineCB
{
    u32 viewport_width;
    u32 viewport_height;
    u32 jump_step; // Jump flood: neighbour offset in pixels for the current step
    f32 width;     // Outline width in pixels

    float4 visible_colour;  // Outline around the parts of the selection that are not occluded
    float4 occluded_colour; // Outline around the parts hidden behind other geometry
};
static_assert(sizeof(OutlineCB) == 48, "OutlineCB must match the HLSL OutlineConstants layout");

// Pick request from the editor (main thread) to the renderer (graphics thread).
// Coordinates are in viewport pixels, origin top-left, same space as m_viewport_width/height.
struct PickRequest
{
    u32 request_id = 0;
    u32 x = 0;
    u32 y = 0;
};

// Result of a pick request, available a few frames after the request.
// object_id is RenderWorldInstance::m_object_id, or RenderWorldInstance::c_invalid_object_id (0) for "nothing".
struct PickResult
{
    u32 request_id = 0;
    u32 object_id = 0;
};

// Information that is needed to represent 1 draw call
struct DrawCall
{
    float4x4 transform;

    // Mesh index buffer
    GraphicsResourceHandle index_buffer;

    // Vertex buffers
    GraphicsResourceHandle vertex_buffer;

    VertexLayoutFlags input_layout_flags;
    GraphicsResourceHandle input_layout;

    // First vertex offset this mesh starts at in the vertex buffer
    u64 first_vertex;

    // First index location offset this mesh starts at in the index buffer
    u64 first_index;

    // The amount of indices associated with this mesh
    u64 index_count;

    // Material (e.g. shaders, textures, constant buffer, input layouts)
    MaterialInstance const* material;

    // RenderWorldInstance::m_object_id of the instance this draw was generated from
    u32 object_id;

#ifdef _DEBUG
    Model const* model;
#endif
};

class Renderer final
{
    friend class RendererDebugTool;

    static constexpr u32 c_max_lights = 2048;

public:
    void init(RenderInterface* render_interface, EngineCfg const& settings, GameCfg const& game_settings, Cli::CommandLine const& cmdline);
    void init_for_window(SDL_Window* wnd);

    u32 get_drawable_width() const { return m_drawable_area_width; }
    u32 get_drawable_height() const { return m_drawable_area_height; }

    void deinit();

    ID3D11Device* get_raw_device() const { return m_device; }
    GraphicsResourceHandle const& get_raw_output_rtv() const { return m_output_texture.get_rtv(); }
    GraphicsResourceHandle const& get_raw_output_tex() const { return m_output_texture.get_resource(); }
    GraphicsResourceHandle const& get_raw_output_non_msaa_tex() const { return m_non_msaa_output_tex; }
    GraphicsResourceHandle const& get_raw_output_non_msaa_srv() const { return m_non_msaa_output_srv; }

    SwapchainHandle get_raw_swapchain() const { return m_swapchain; }

    IWICImagingFactory* get_raw_wic() const { return m_wic_factory; }
#if FEATURE_D2D
    ID2D1Factory* get_raw_d2d_factory() const { return m_d2d_factory; }
    ID2D1RenderTarget* get_2d_draw_ctx() const { return m_d2d_rt; }
    ID2D1SolidColorBrush* get_2d_color_brush() const { return m_color_brush; }
#endif
    IDWriteFactory* get_raw_dwrite_factory() const { return m_dwrite_factory; }
    DXGI_FORMAT get_swapchain_format() const { return m_swapchain_format; }

    void update_viewport(u32 x, u32 y, u32 w, u32 h)
    {
        m_viewport_pos.x = static_cast<f32>(x);
        m_viewport_pos.y = static_cast<f32>(y);
        m_viewport_width = w;
        m_viewport_height = h;
    }

    // Respond to external swapchain change requests
    void resize_swapchain(u32 w, u32 h);

    void pre_render(RenderContext& ctx, RenderWorld const& world);

    // Rendering passes and commands
    void draw_view(RenderContext& ctx, RenderWorld const& world, RenderPass pass);
    void draw_world(RenderContext& ctx, RenderWorld const& world, ViewParams const& params);

    void prepare_shadow_pass();

    // Call at start of frame to setup default state
    void begin_frame(RenderContext& ctx);

    // Call at end to make sure the required systems are flushed
    void end_frame(RenderContext& ctx);

    // Renders the shadow pass for this world. (Currently just CSM)
    void draw_shadow_pass(RenderContext& ctx, RenderWorld const& world);

    // Renders a zprepass for the world
    void draw_z_pre_pass(RenderContext& ctx, RenderWorld const& world);

    // Renders the opaque pass
    void draw_opaque_pass(RenderContext& ctx, RenderWorld const& world);

    // Renders the final post processing pass. For now we also render ImGui and other debug code in here.
    void draw_post(RenderContext& ctx, RenderWorld const& world, std::shared_ptr<OverlayManager> const& overlays, bool do_imgui = true);

    // Copies the last rendered main frustum depth to be used as input during the main pass
    void copy_depth(RenderContext& ctx);

    // Mouse picking (object id pass).
    // request_pick / consume_pick_result are safe to call from any thread (the editor calls them on the main thread).
    // Only the latest request is kept: a newer request replaces one that has not been rendered yet.
    void request_pick(PickRequest const& request);
    std::optional<PickResult> consume_pick_result();

    // Graphics thread. Renders the object id target if a pick is pending, copies the requested texel
    // to a staging texture and polls earlier copies without stalling. Changes the bound render target.
    void draw_object_id_pass(RenderContext& ctx, RenderWorld const& world);

    // Selection outline. The selected object id is set from the main thread (0 = no selection, no outline work).
    void set_selected_object_id(u32 object_id) { m_selected_object_id.store(object_id, std::memory_order_relaxed); }
    u32 get_selected_object_id() const { return m_selected_object_id.load(std::memory_order_relaxed); }

    f32 get_outline_width() const { return m_outline_width; }
    void set_outline_width(f32 width) { m_outline_width = width; }

    // Graphics thread, after the opaque pass. Renders the selection mask and runs the jump flood.
    // Re-binds the main HDR target + depth afterwards because draw_post's 3D overlays draw into whatever is bound.
    void draw_outline_mask_pass(RenderContext& ctx, RenderWorld const& world);

private:
    void release_frame_resources();
    void release_device_resources();

    Math::Frustum get_frustum_world(RenderWorld const& world, u32 cam) const;

    Math::Frustum get_cascade_frustum(std::shared_ptr<RenderWorldCamera> const& camera, u32 cascade, u32 num_cascades) const;

    // Helper to setup the render state based on material
    void setup_renderstate(RenderContext& ctx, GraphicsResourceHandle vertex_layout, VertexLayoutFlags flags, MaterialInstance const* material, ViewParams const& params);

    // Object id pass helpers (graphics thread)
    void create_object_id_targets(u32 w, u32 h);
    void release_object_id_targets();
    void poll_pick_readbacks(RenderContext& ctx);

    // Selection outline helpers (graphics thread)
    void create_outline_targets(u32 w, u32 h);
    void release_outline_targets();
    void draw_fullscreen_pass(RenderContext& ctx, std::shared_ptr<Shader> const& ps, GraphicsResourceHandle rtv, Span<GraphicsResourceHandle> srvs);
    void update_outline_cb(RenderContext& ctx, u32 jump_step);
    void draw_outline_composite(RenderContext& ctx);

    // Rendering
    void render_post_predebug(RenderContext& ctx);
    void render_post_postdebug(RenderContext& ctx);

    struct PerfStats
    {
        u32 n_draws;
        u32 n_primitives;
    };
    PerfStats const& get_stats() const { return m_frame_stats; }

private:
    PerfStats m_frame_stats{};

    // 0: Game camera | 1: Debug camera
    u32 m_active_cam = 0;
    EngineCfg m_engine_settings{};
    GameCfg m_game_settings{};

    MSAAMode m_msaa = MSAAMode::Off;
    SDL_Window* m_window = nullptr;
    RenderInterface* m_ri = nullptr;

    DXGI_FORMAT m_swapchain_format = DXGI_FORMAT_UNKNOWN;

    SwapchainHandle m_swapchain;
    GraphicsResourceHandle m_swapchain_rtv;
    GraphicsResourceHandle m_swapchain_srv;

    ID3D11Device* m_device = nullptr;

    // Intermediate MSAA game output.
    // These textures get resolved to the swapchain before presenting
    Texture m_output_texture;
    GraphicsResourceHandle m_non_msaa_output_tex;
    GraphicsResourceHandle m_non_msaa_output_srv;
    GraphicsResourceHandle m_non_msaa_output_tex_copy;
    GraphicsResourceHandle m_non_msaa_output_srv_copy;

    GraphicsResourceHandle m_non_msaa_output_rtv;
    GraphicsResourceHandle m_output_depth;
    GraphicsResourceHandle m_output_depth_copy;
    GraphicsResourceHandle m_output_depth_srv;
    GraphicsResourceHandle m_output_depth_srv_copy;
    GraphicsResourceHandle m_output_dsv;

    // D2D resources to support D2D1 on D3D11
    ID2D1Factory* m_d2d_factory = nullptr;
    IWICImagingFactory* m_wic_factory = nullptr;
    ID2D1RenderTarget* m_d2d_rt = nullptr;
    IDWriteFactory* m_dwrite_factory = nullptr;
    ID2D1SolidColorBrush* m_color_brush = nullptr;
    DXGI_SAMPLE_DESC m_aa_desc{};
    D2D1_ANTIALIAS_MODE m_d2d_aa_mode{};

    // Shadow mapping
    GraphicsResourceHandle m_shadow_map;
    GraphicsResourceHandle m_shadow_map_dsv[MAX_CASCADES];
    GraphicsResourceHandle m_shadow_map_srv;
    GraphicsResourceHandle m_debug_shadow_map_srv[MAX_CASCADES];

    std::unique_ptr<GPUStructuredBuffer> m_light_buffer;
    std::unique_ptr<GPUByteBuffer> m_tile_light_index_buffer;
    std::unique_ptr<GPUByteBuffer> m_per_tile_info_buffer;
    std::unique_ptr<ConstantBuffer> m_fplus_cb;
    std::shared_ptr<Shader> m_fplus_cull_shader;

    // Constant buffers
    ConstantBufferRef m_cb_global;
    ConstantBufferRef m_cb_model;
    ConstantBufferRef m_cb_debug;
    ConstantBufferRef m_cb_post;

    u32 m_num_lights = 0;
    u32 m_num_directional_lights = 0;
    u32 m_num_tiles_x = 0;

    // Cubemap
    ComPtr<ID3D11Texture2D> m_cubemap;
    GraphicsResourceHandle m_cubemap_srv;

    std::unique_ptr<class RendererDebugTool> m_debug_tool;

    // Rendering parameters
    u32 m_viewport_width = 0;
    u32 m_viewport_height = 0;
    float2 m_viewport_pos{};

    u32 m_drawable_area_width = 0;
    u32 m_drawable_area_height = 0;

    std::unique_ptr<DirectX::DX11::CommonStates> m_states = nullptr;
    std::unique_ptr<DirectX::DX11::BasicEffect> m_common_effect = nullptr;
    ComPtr<ID3D11InputLayout> m_layout = nullptr;

    std::unique_ptr<class VisibilityManager> m_visibility;

    std::vector<DrawCall> m_draw_calls;

    // Object id pass (mouse picking).
    // Non-MSAA R32_UINT target plus its own depth buffer, so it works whether or not the main target is MSAA.
    GraphicsResourceHandle m_object_id_tex;
    GraphicsResourceHandle m_object_id_rtv;
    GraphicsResourceHandle m_object_id_depth;
    GraphicsResourceHandle m_object_id_dsv;
    std::shared_ptr<Shader> m_object_id_ps;

    // Ring of 1x1 staging textures. A slot is in flight from CopySubresourceRegion until Map succeeds.
    static constexpr u32 c_pick_readback_count = 3;
    struct PickReadback
    {
        GraphicsResourceHandle staging;
        u32 request_id = 0;
        bool in_flight = false;
    };
    std::array<PickReadback, c_pick_readback_count> m_pick_readbacks{};
    u32 m_pick_write_slot = 0;

    // Shared between the main thread and the graphics thread, guarded by m_pick_cs
    std::mutex m_pick_cs;
    std::optional<PickRequest> m_pending_pick;
    std::optional<PickResult> m_pick_result;

    // Selection outline.
    // m_outline_mask is R8G8_UNORM with the main target's sample count so it can share m_output_dsv:
    //   R = coverage (selected object drawn without depth test), G = visible (drawn with LessEqual against scene depth).
    // With MSAA it is resolved into m_outline_mask_resolved; m_outline_mask_srv is whichever one the passes sample.
    std::atomic<u32> m_selected_object_id = 0;
    bool m_outline_ready = false; // The jump flood ran this frame, so the composite has valid input
    f32 m_outline_width = 3.0f;   // Guess: default width in pixels
    float4 m_outline_visible_colour = float4(1.0f, 0.55f, 0.1f, 1.0f);  // Guess: default colour
    float4 m_outline_occluded_colour = float4(0.5f, 0.275f, 0.05f, 0.6f); // Guess: visible RGB * 0.5, alpha 0.6

    GraphicsResourceHandle m_outline_mask;
    GraphicsResourceHandle m_outline_mask_rtv;
    GraphicsResourceHandle m_outline_mask_resolved;
    GraphicsResourceHandle m_outline_mask_srv;

    // Jump flood ping-pong targets (R16G16_UINT, nearest seed pixel per texel)
    std::array<GraphicsResourceHandle, 2> m_outline_jfa_tex;
    std::array<GraphicsResourceHandle, 2> m_outline_jfa_rtv;
    std::array<GraphicsResourceHandle, 2> m_outline_jfa_srv;
    u32 m_outline_jfa_result = 0; // Index of the ping-pong target holding the final jump flood result
    u32 m_outline_draw_object_id = 0; // Selected id sampled once per frame, so both mask draws use the same one

    ConstantBufferRef m_cb_outline;
    std::shared_ptr<Shader> m_outline_mask_ps;
    std::shared_ptr<Shader> m_outline_jfa_init_ps;
    std::shared_ptr<Shader> m_outline_jfa_step_ps;
    std::shared_ptr<Shader> m_outline_composite_ps;
    std::shared_ptr<Shader> m_fullscreen_vs;

    // State tracking
    struct
    {
        std::shared_ptr<Shader const> vs;
        std::shared_ptr<Shader const> ps;
        ID3D11InputLayout* input_layout = nullptr;
        ID3D11RasterizerState* rs = nullptr;
    } m_prev_render_state;
};

} // namespace Graphics
