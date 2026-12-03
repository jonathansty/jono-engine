#pragma once

#include "graphics/RenderWorld.h"

#include <span>

struct IOverlay;
struct ImDrawData;
class ModelHandle;

// Shadow bias tweakables (RendererDebug window). See the comment above compute_shadow in Shadows.hlsl for what they do.
struct ShadowBiasSettings
{
    enum class CullMode : s32
    {
        Back,  // Default. Casters render their lit side.
        Front, // Casters render their back faces: acne moves to the unlit side, but open meshes (planes) stop casting.
        None,
    };

    // Rasterizer bias of the shadow pass (D3D11_RASTERIZER_DESC). With a D32_FLOAT shadow map one unit of DepthBias is
    // 2^(exponent(depth) - 23), so it depends on where the caster sits in the light's depth range. Prefer the slope bias.
    // Defaults tuned by eye on the ducks scene: no acne or self-shadowing.
    s32 depth_bias = 780;
    f32 slope_scaled_depth_bias = 3.65f; // Multiplied with the caster's depth change per shadow texel
    f32 depth_bias_clamp = 0.0021f;      // Max total raster bias in normalized depth (0 = no clamp)

    // Receiver offset along the geometric normal, in shadow texels of the cascade being sampled
    f32 normal_offset = 1.5f;

    CullMode cull_mode = CullMode::Back;

    bool operator==(ShadowBiasSettings const&) const = default;
};

// Debug switches the renderer reads. Copied from the ImGui-edited globals once per frame, so the graphics thread never
// reads them while the main thread writes them.
struct RenderDebugFlags
{
    s32 debug_mode = 0;
    bool enable_shadow_rendering = true;
    std::array<bool, MAX_CASCADES> enable_cascade{};
    bool force_all_visible = false;
    bool show_shadow_debug = false;
    ShadowBiasSettings shadow_bias{};
};

// A span into a frame slot's FrameArena, stamped with the index of the frame that allocated it.
//
// The arena is reset when its slot is reused, after which the span points at another frame's data (or 0xCD fill in
// debug builds). Reading through get() with the index of the frame being rendered catches a view that outlived its
// frame, e.g. one cached in the Renderer's per-instance state, instead of silently reading the wrong parameters.
template <typename T>
struct RenderParamView
{
    std::span<T> data;
    u64 frame_index = ~0ull;

    std::span<T> get(u64 current_frame_index) const
    {
        ASSERTMSG(frame_index == current_frame_index, "RenderParamView used outside the frame that allocated it");
        return data;
    }

    size_t size() const { return data.size(); }
};

// Snapshot of everything the graphics thread needs to render one frame.
//
// Built by GraphicsThread::sync on the main thread into that frame slot's FrameArena, then handed to the graphics thread,
// which owns it until it signals the frame is done. Everything in it is plain data or a raw pointer:
// - spans point into the same arena and die with the next reset of that arena,
// - raw pointers to shared objects (models) stay valid because anything removed from the RenderWorld is kept alive in the
//   slot's deferred-release list until the frame slot is reused.
//
// The graphics thread may modify its frame (camera aspect, light cascades) but nothing in it outlives the frame.
// State that has to persist across frames lives in the Renderer's instance state table, keyed by object id.
struct RenderFrame
{
    // Instances as a struct of arrays: index i in every span describes the same instance
    struct Instances
    {
        std::span<u32> object_ids;
        std::span<float4x4> transforms;
        std::span<ModelHandle const*> models;
        std::span<u32> material_params_versions;
        // Copies of the instances' parameter overrides, also in the arena (the main thread may change the originals).
        // Stamped with frame_index: read them with material_params[i].get(frame.frame_index).
        std::span<RenderParamView<MaterialParamOverride const>> material_params;

        size_t size() const { return object_ids.size(); }
        bool empty() const { return object_ids.empty(); }
    };

    struct ViewportRect
    {
        u32 x = 0;
        u32 y = 0;
        u32 width = 0;
        u32 height = 0;
    };

    u64 frame_index = 0;

    Instances instances;
    std::span<RenderWorldCamera> cameras;
    std::span<RenderWorldLight> lights;
    u32 active_camera = 0;

    // Viewport inside the window (the editor's viewport panel, or the full window without an editor)
    ViewportRect viewport;
    uint2 window_size{};

    bool use_d3d = true;
    bool use_d2d = false;
    bool vsync_enabled = false;
    // The window was resized: the graphics thread resizes the swapchain to window_size before rendering this frame
    // (GraphicsThread::do_frame). The main thread never resizes it itself.
    bool recreate_swapchain = false;

    // Selection outline
    u32 selected_object_id = RenderWorldInstance::c_invalid_object_id;
    f32 outline_width = 0.0f;

    RenderDebugFlags debug;

    // Overlays that were open when the frame was built. Their render_3d runs on the graphics thread.
    std::span<IOverlay*> overlays;

    // ImGui draw data for the main viewport (owned by the frame slot, cloned from ImGui in sync). Null to skip ImGui.
    ImDrawData* imgui_draw_data = nullptr;

    // Renderer::get_target_generation() when the main thread started building this frame's UI. The graphics thread skips
    // the UI if the window-sized targets (the viewport texture the UI shows) were recreated after that.
    u32 ui_target_generation = 0;

    RenderWorldCamera* get_view_camera() { return active_camera < cameras.size() ? &cameras[active_camera] : nullptr; }
    RenderWorldCamera const* get_view_camera() const { return active_camera < cameras.size() ? &cameras[active_camera] : nullptr; }
};
