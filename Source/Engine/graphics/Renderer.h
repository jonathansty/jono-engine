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

struct RenderFrame;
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
    s32 debug_mode = 0; // g_debug_mode for this frame (see RenderFrame::debug)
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

    // Safe to call from any thread
    u32 get_drawable_width() const { return m_drawable_area_width.load(std::memory_order_relaxed); }
    u32 get_drawable_height() const { return m_drawable_area_height.load(std::memory_order_relaxed); }

    void deinit();

    ID3D11Device* get_raw_device() const { return m_device; }
    GraphicsResourceHandle const& get_raw_output_rtv() const { return m_output_texture.get_rtv(); }
    GraphicsResourceHandle const& get_raw_output_tex() const { return m_output_texture.get_resource(); }
    GraphicsResourceHandle const& get_raw_output_non_msaa_tex() const { return m_non_msaa_output_tex; }
    GraphicsResourceHandle const& get_raw_output_non_msaa_srv() const { return m_non_msaa_output_srv; }

    SwapchainHandle get_raw_swapchain() const { return m_swapchain; }

    // Frames the CPU may queue ahead of the GPU (1..16, DXGI default 3). Init time or graphics thread: it calls into the
    // swapchain, which Present uses on the graphics thread.
    void set_max_frame_latency(u32 latency);
    u32 get_max_frame_latency() const { return m_max_frame_latency; }

    // Main thread, exactly once per Present, before sampling input: blocks until the swapchain can take another frame
    // without exceeding the max frame latency. No-op when the waitable object is unavailable. The handle is created with
    // the swapchain during init, before the main loop runs, and closed in deinit.
    void wait_for_frame_latency();

    IWICImagingFactory* get_raw_wic() const { return m_wic_factory; }
#if FEATURE_D2D
    ID2D1Factory* get_raw_d2d_factory() const { return m_d2d_factory; }
    ID2D1RenderTarget* get_2d_draw_ctx() const { return m_d2d_rt; }
    ID2D1SolidColorBrush* get_2d_color_brush() const { return m_color_brush; }
#endif
    IDWriteFactory* get_raw_dwrite_factory() const { return m_dwrite_factory; }
    DXGI_FORMAT get_swapchain_format() const { return m_swapchain_format; }

    RendererDebugTool const* get_debug_tool() const { return m_debug_tool.get(); }

    // Recreates the swapchain and every window-sized target. Graphics thread (or before it starts): the main thread asks
    // for it through RenderFrame::recreate_swapchain. The viewport rectangle itself comes from each RenderFrame.
    void resize_swapchain(u32 w, u32 h);

    // Main thread: the viewport texture (final tone-mapped output) for ImGui::Image, and the generation it belongs to.
    // Read get_target_generation() before get_published_output_srv(), and store it in the frame that uses the texture:
    // the graphics thread skips that frame's UI if the targets were recreated in between.
    ID3D11ShaderResourceView* get_published_output_srv() const { return m_published_output_srv.load(std::memory_order_relaxed); }
    u32 get_target_generation() const { return m_target_generation.load(std::memory_order_acquire); }

    // The frame being rendered, between begin_frame and end_frame. Graphics thread (overlays' render_3d).
    RenderFrame const* get_current_frame() const { return m_current_frame; }

    // Updates the per-instance renderer state (finalise, material overrides), cameras, lights, visibility and light culling
    void pre_render(RenderContext& ctx, RenderFrame& frame);

    // Rendering passes and commands
    void draw_view(RenderContext& ctx, RenderFrame const& frame, RenderPass pass);
    void draw_world(RenderContext& ctx, RenderFrame const& frame, ViewParams const& params);

    void prepare_shadow_pass();

    // (Re)creates the shadow pass rasterizer state when the bias settings changed. Graphics thread.
    void update_shadow_rasterizer_state();

    // Call at start of frame to setup default state
    void begin_frame(RenderContext& ctx, RenderFrame const& frame);

    // Call at end to make sure the required systems are flushed
    void end_frame(RenderContext& ctx);

    // Renders the shadow pass for this world. (Currently just CSM)
    void draw_shadow_pass(RenderContext& ctx, RenderFrame const& frame);

    // Renders a zprepass for the world
    void draw_z_pre_pass(RenderContext& ctx, RenderFrame const& frame);

    // Renders the opaque pass
    void draw_opaque_pass(RenderContext& ctx, RenderFrame const& frame);

    // Renders the final post processing pass. For now we also render ImGui and the overlays' 3D debug drawing in here.
    void draw_post(RenderContext& ctx, RenderFrame const& frame);

    // Copies the last rendered main frustum depth to be used as input during the main pass
    void copy_depth(RenderContext& ctx);

    // Mouse picking (object id pass).
    // request_pick / consume_pick_result are safe to call from any thread (the editor calls them on the main thread).
    // Only the latest request is kept: a newer request replaces one that has not been rendered yet.
    void request_pick(PickRequest const& request);
    std::optional<PickResult> consume_pick_result();

    // Graphics thread. Renders the object id target if a pick is pending, copies the requested texel
    // to a staging texture and polls earlier copies without stalling. Changes the bound render target.
    void draw_object_id_pass(RenderContext& ctx, RenderFrame const& frame);

    // Selection outline width in pixels. Main thread; copied into each RenderFrame.
    f32 get_outline_width() const { return m_outline_width; }
    void set_outline_width(f32 width) { m_outline_width = width; }

    // Graphics thread, after the opaque pass. Renders the selection mask (RenderFrame::selected_object_id, 0 = no outline work)
    // and runs the jump flood. Re-binds the main HDR target + depth afterwards because draw_post's 3D overlays draw into
    // whatever is bound.
    void draw_outline_mask_pass(RenderContext& ctx, RenderFrame const& frame);

    struct PerfStats
    {
        u32 n_draws;
        u32 n_primitives;
    };

    // Stats of the last completed frame. Safe to call from any thread.
    PerfStats get_stats() const { return { m_published_draws.load(std::memory_order_relaxed), m_published_primitives.load(std::memory_order_relaxed) }; }

    Math::Frustum get_frustum_world(RenderFrame const& frame, u32 cam) const;
    Math::Frustum get_cascade_frustum(RenderWorldCamera const& camera, u32 cascade, u32 num_cascades) const;

private:
    void release_frame_resources();
    void release_device_resources();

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

    // Renderer-side state of one RenderWorldInstance, keyed by object id. Graphics thread only.
    struct InstanceState
    {
        ModelHandle const* model = nullptr;
        bool is_finalised = false;
        u32 material_params_version = 0;
        u64 last_seen_frame = 0;

        // Per model material slot. Only slots with parameter overrides get their own MaterialInstance; others use the model's.
        std::vector<std::shared_ptr<MaterialInstance>> material_overrides;

        MaterialInstance const* get_material(Model const* model, u32 idx) const;
    };

    // Creates/updates the state of every instance in the frame, finalises newly loaded ones and prunes states of instances
    // that are no longer in the frame. Fills m_frame_instance_states.
    void update_instance_states(RenderFrame const& frame);

private:
    PerfStats m_frame_stats{};
    std::atomic<u32> m_published_draws = 0;
    std::atomic<u32> m_published_primitives = 0;

    std::unordered_map<u32, InstanceState> m_instance_states;

    RenderFrame const* m_current_frame = nullptr;

    std::atomic<ID3D11ShaderResourceView*> m_published_output_srv = nullptr;
    std::atomic<u32> m_target_generation = 0;

    // Debug switches of the frame being rendered (RenderFrame::debug). Graphics thread.
    s32 m_debug_mode = 0;
    bool m_shadows_enabled = true;
    std::array<bool, MAX_CASCADES> m_cascades_enabled{};
    ShadowBiasSettings m_shadow_bias{};

    // m_frame_instance_states[i] is the state of RenderFrame::instances[i], or null if that instance is not ready to render
    std::vector<InstanceState const*> m_frame_instance_states;

    EngineCfg m_engine_settings{};
    GameCfg m_game_settings{};

    MSAAMode m_msaa = MSAAMode::Off;
    SDL_Window* m_window = nullptr;
    RenderInterface* m_ri = nullptr;

    DXGI_FORMAT m_swapchain_format = DXGI_FORMAT_UNKNOWN;

    SwapchainHandle m_swapchain;
    u32 m_max_frame_latency = 3;
    HANDLE m_frame_latency_waitable = nullptr;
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
    static constexpr u32 c_shadow_map_size = 2048;

    // Shadow pass rasterizer states (culling + depth bias) and the settings they were created with.
    // m_shadow_rs uses ShadowBiasSettings::cull_mode, m_shadow_rs_double_sided the same bias with no culling.
    GraphicsResourceHandle m_shadow_rs;
    GraphicsResourceHandle m_shadow_rs_double_sided;
    std::optional<ShadowBiasSettings> m_shadow_rs_settings;
    GraphicsResourceHandle m_debug_shadow_map_srv[MAX_CASCADES];

    std::unique_ptr<GPUStructuredBuffer> m_light_buffer;
    std::unique_ptr<GPUStructuredBuffer> m_tile_light_index_buffer;
    std::unique_ptr<GPUStructuredBuffer> m_per_tile_info_buffer;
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

    // Written on the graphics thread (swapchain resize), read by the main thread for the viewport texture UVs
    std::atomic<u32> m_drawable_area_width = 0;
    std::atomic<u32> m_drawable_area_height = 0;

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
    bool m_outline_ready = false; // The jump flood ran this frame, so the composite has valid input
    f32 m_outline_width = 3.0f; // Guess: default width in pixels. Main thread; the passes use m_outline_draw_width.
    f32 m_outline_draw_width = 3.0f; // RenderFrame::outline_width of the frame being rendered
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
    u32 m_outline_draw_object_id = 0; // RenderFrame::selected_object_id of the frame being rendered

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
