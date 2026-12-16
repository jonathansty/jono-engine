#pragma once

struct SDL_Window;

#include "Graphics.h"
#include "ConstantBuffer.h"
#include "StructuredBuffer.h"
#include "EngineCfg.h"
#include "GameSettings.h"

#include "Debug/OverlayManager.h"
#include "core/Math.h"

#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

#include "Visibility.h"
#include "RendererDebug.h"

#include "shaders/CommonShared.h"

#include "Graphics/GpuDevice.h"
#include "Graphics/RenderContext.h"
#include "Graphics/PipelineCache.h"
#include "Graphics/VertexLayout.h"
#include "gfx/rhi.h"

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
inline bool is_depth_pass(RenderPass pass)
{
    return pass == RenderPass::ZPrePass || (pass >= RenderPass::ShadowCSM0 && pass <= RenderPass::ShadowCSM3);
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
    gfx::Viewport viewport;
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

// Mirrors `ModelConstants` in CommonScene.slang. Keep the field order and padding in sync.
struct alignas(16) ModelCB
{
    float4x4 world;
    float4x4 wv;
    float4x4 wvp;

    // g_ObjectId: written by the object id pass (RenderPass::ObjectId). Starts a new 16-byte register.
    u32 object_id;
    u32 pad[3];
};
static_assert(sizeof(ModelCB) == 3 * 64 + 16, "ModelCB must match the Slang ModelConstants layout");

// Mirrors `OutlineConstants` in Outline.slang. Keep the field order and padding in sync.
struct alignas(16) OutlineCB
{
    u32 viewport_width;
    u32 viewport_height;
    u32 jump_step; // Jump flood: neighbour offset in pixels for the current step
    f32 width;     // Outline width in pixels

    float4 visible_colour;  // Outline around the parts of the selection that are not occluded
    float4 occluded_colour; // Outline around the parts hidden behind other geometry
};
static_assert(sizeof(OutlineCB) == 48, "OutlineCB must match the Slang OutlineConstants layout");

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
constexpr uint32_t MAX_VERTEX_STREAMS = 4;
struct DrawCall
{
    float4x4 transform;

    // Mesh index buffer
    gfx::BufferHandle index_buffer;

    // Vertex buffers
    uint32_t num_vertex_streams = 0;
    ModelVertexStream vertex_streams[MAX_VERTEX_STREAMS];

    VertexLayoutFlags input_layout_flags;

    // First vertex offset this mesh starts at in the vertex buffer
    u64 first_vertex;

    // First index location offset this mesh starts at in the index buffer
    u64 first_index;

    // The amount of indices associated with this mesh
    u64 index_count;

    // Material (e.g. shaders, textures, constant buffer)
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
    void init(GpuDevice& device, EngineCfg const& settings, GameCfg const& game_settings, Cli::CommandLine const& cmdline);
    void init_for_window(SDL_Window* window);

    // Safe to call from any thread
    u32 get_drawable_width() const { return m_drawable_area_width.load(std::memory_order_relaxed); }
    u32 get_drawable_height() const { return m_drawable_area_height.load(std::memory_order_relaxed); }

    void deinit();

    RendererDebugTool const* get_debug_tool() const { return m_debug_tool.get(); }

    // Recreates the swapchain and every window-sized target. Graphics thread (or before it starts): the main thread asks
    // for it through RenderFrame::recreate_swapchain. The viewport rectangle itself comes from each RenderFrame.
    void resize_swapchain(u32 w, u32 h);

    // Main thread: the viewport texture (final tone-mapped output) for ImGui::Image, and the generation it belongs to.
    // Read get_target_generation() before get_published_output_tex_id(), and store it in the frame that uses the texture:
    // the graphics thread skips that frame's UI if the targets were recreated in between.
    void* get_published_output_tex_id() const { return m_published_output_tex_id.load(std::memory_order_relaxed); }
    u32 get_target_generation() const { return m_target_generation.load(std::memory_order_acquire); }

    // The frame being rendered, between begin_frame and end_frame. Graphics thread (overlays' render_3d).
    RenderFrame const* get_current_frame() const { return m_current_frame; }

    // Updates the per-instance renderer state (finalise, material overrides), cameras, lights, visibility and light culling
    void pre_render(RenderContext& ctx, RenderFrame& frame);

    // Rendering passes and commands
    void draw_view(RenderContext& ctx, RenderFrame const& frame, RenderPass pass);
    void draw_world(RenderContext& ctx, RenderFrame const& frame, ViewParams const& params);

    void prepare_shadow_pass();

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

    // Renders 3D debug overlays (LineBatch) into the HDR target
    void draw_debug_pass(RenderContext& ctx, RenderFrame const& frame);

    TargetFormats const& get_hdr_target_formats() const { return m_hdr_targets; }

    // Renders the final post processing pass.
    void draw_post(RenderContext& ctx, RenderFrame const& frame);

    // Copies the last rendered main frustum depth to be used as input during the main pass
    void copy_depth(RenderContext& ctx);

    // Mouse picking (object id pass).
    // request_pick / consume_pick_result are safe to call from any thread (the editor calls them on the main thread).
    // Only the latest request is kept: a newer request replaces one that has not been rendered yet.
    void request_pick(PickRequest const& request);
    std::optional<PickResult> consume_pick_result();

    // Graphics thread. Renders the object id target if a pick is pending, copies the requested texel
    // to a staging buffer and polls earlier copies without stalling.
    void draw_object_id_pass(RenderContext& ctx, RenderFrame const& frame);

    // Selection outline width in pixels. Main thread; copied into each RenderFrame.
    f32 get_outline_width() const { return m_outline_width; }
    void set_outline_width(f32 width) { m_outline_width = width; }

    // Graphics thread, after the opaque pass. Renders the selection mask (RenderFrame::selected_object_id, 0 = no outline work)
    // and runs the jump flood.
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
    void create_window_targets(u32 w, u32 h);
    void release_frame_resources();
    void dispatch_forward_plus_cull(RenderContext& ctx, RenderFrame const& frame);

    // Object id pass helpers (graphics thread)
    void create_object_id_targets(u32 w, u32 h);
    void release_object_id_targets();
    void poll_pick_readbacks(RenderContext& ctx);

    // Selection outline helpers (graphics thread)
    void create_outline_targets(u32 w, u32 h);
    void release_outline_targets();
    void draw_outline_composite(RenderContext& ctx);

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

    std::atomic<void*> m_published_output_tex_id = nullptr;
    void* m_viewport_imgui_tex_id = nullptr;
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
    u32 m_sample_count = 1;
    gfx::ColorFormat m_depth_format = gfx::ColorFormat::D32Sfloat;

    SDL_Window* m_window = nullptr;
    GpuDevice* m_device = nullptr;

    // Window-sized render targets
    gfx::ImageHandle m_hdr_target;
    gfx::ImageHandle m_hdr_resolved;
    gfx::ImageHandle m_sdr_target;
    gfx::ImageHandle m_depth_target;
    gfx::ImageHandle m_depth_copy;

    // Shadow mapping
    gfx::ImageHandle m_shadow_map;
    static constexpr u32 c_shadow_map_size = 2048;

    // Forward+ lighting (one light buffer per frame slot to prevent CPU/GPU write race)
    std::array<std::unique_ptr<GPUStructuredBuffer>, g_maxFramesInFlight> m_light_buffers;
    std::unique_ptr<GPUStructuredBuffer> m_tile_light_index_buffer;
    std::unique_ptr<GPUStructuredBuffer> m_per_tile_info_buffer;
    std::unique_ptr<GPUStructuredBuffer> m_dummy_zero_buffer;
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
    u32 m_tile_buffer_capacity = 0;

    std::unique_ptr<class RendererDebugTool> m_debug_tool;

    // Rendering parameters
    u32 m_viewport_width = 0;
    u32 m_viewport_height = 0;
    float2 m_viewport_pos{};

    // Written on the graphics thread (swapchain resize), read by the main thread for the viewport texture UVs
    std::atomic<u32> m_drawable_area_width = 0;
    std::atomic<u32> m_drawable_area_height = 0;

    std::unique_ptr<class VisibilityManager> m_visibility;

    std::vector<DrawCall> m_draw_calls;

    // Object id pass (mouse picking).
    // Non-MSAA R32Uint target plus its own depth buffer, so it works whether or not the main target is MSAA.
    gfx::ImageHandle m_object_id_tex;
    gfx::ImageHandle m_object_id_depth;
    std::shared_ptr<Shader> m_object_id_ps;

    // Ring of 1x1 staging buffers for non-blocking mouse pick readback.
    static constexpr u32 c_pick_readback_count = 3;
    struct PickReadback
    {
        gfx::BufferHandle staging;
        u32 request_id = 0;
        u64 submit_frame = 0;
        bool in_flight = false;
    };
    std::array<PickReadback, c_pick_readback_count> m_pick_readbacks{};
    u32 m_pick_write_slot = 0;

    // Shared between the main thread and the graphics thread, guarded by m_pick_cs
    std::mutex m_pick_cs;
    std::optional<PickRequest> m_pending_pick;
    std::optional<PickResult> m_pick_result;

    // Selection outline.
    // m_outline_mask is R8G8Unorm with the main target's sample count so it can share m_depth_target:
    //   R = coverage (selected object drawn without depth test), G = visible (drawn with LessEqual against scene depth).
    // With MSAA it is resolved into m_outline_mask_resolved.
    bool m_outline_ready = false; // The jump flood ran this frame, so the composite has valid input
    f32 m_outline_width = 3.0f; // Guess: default width in pixels. Main thread; the passes use m_outline_draw_width.
    f32 m_outline_draw_width = 3.0f; // RenderFrame::outline_width of the frame being rendered
    float4 m_outline_visible_colour = float4(1.0f, 0.55f, 0.1f, 1.0f);  // Guess: default colour
    float4 m_outline_occluded_colour = float4(0.5f, 0.275f, 0.05f, 0.6f); // Guess: visible RGB * 0.5, alpha 0.6

    gfx::ImageHandle m_outline_mask;
    gfx::ImageHandle m_outline_mask_resolved;

    // Jump flood ping-pong targets (R16G16Uint, nearest seed pixel per texel)
    std::array<gfx::ImageHandle, 2> m_outline_jfa_tex;
    u32 m_outline_jfa_result = 0; // Index of the ping-pong target holding the final jump flood result
    u32 m_outline_draw_object_id = 0; // RenderFrame::selected_object_id of the frame being rendered

    ConstantBufferRef m_cb_outline;
    std::shared_ptr<Shader> m_outline_mask_ps;
    std::shared_ptr<Shader> m_outline_jfa_init_ps;
    std::shared_ptr<Shader> m_outline_jfa_step_ps;
    std::shared_ptr<Shader> m_outline_composite_ps;
    std::shared_ptr<Shader> m_fullscreen_vs;
    std::shared_ptr<Shader> m_post_vx_shader;
    std::shared_ptr<Shader> m_post_px_shader;

    // Target formats for pipeline keys
    TargetFormats m_hdr_targets{};
    TargetFormats m_depth_only_targets{};
    TargetFormats m_sdr_targets{};
    TargetFormats m_shadow_targets{};
    TargetFormats m_object_id_targets{};
    TargetFormats m_outline_mask_targets{};
    TargetFormats m_outline_jfa_targets{};
};

} // namespace Graphics
