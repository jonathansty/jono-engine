#include "engine.pch.h"
#include "RendererDebug.h"

#include "GameEngine.h"
#include "graphics/Renderer.h"
#include "graphics/RenderFrame.h"
#include "graphics/ShaderCache.h"
#include "Debug.h"

namespace Graphics
{

bool RendererDebugTool::s_force_all_visible = false;
ShadowBiasSettings RendererDebugTool::s_shadow_bias{};

RendererDebugTool::RendererDebugTool(Renderer* owner)
  : DebugOverlay(true, "RendererDebug")
  , m_renderer(owner)
  , m_show_shadow_debug(false)
{
}

void RendererDebugTool::render_overlay()
{
    render_debug_tool();
    render_shader_tool();
}

void RendererDebugTool::render_3d(RenderContext& ctx)
{
    RenderFrame const* frame_ptr = m_renderer->get_current_frame();
    if (!frame_ptr)
    {
        return;
    }
    RenderFrame const& frame = *frame_ptr;

    RenderWorldCamera const* camera = frame.get_view_camera();
    if (!camera)
    {
        return;
    }

    if (!m_batch)
    {
        m_batch = std::make_shared<Debug::LineBatch>();
    }

    m_batch->begin();

#if 0
	// Debug cube rendering test
	{
        auto box = Debug::BoundingBox{ { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } };
        Debug::draw(m_batch.get(), box, { 1.0f, 1.0f, 1.0f, 1.0f });

        box = Debug::BoundingBox{ { 10.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } };
        Debug::draw(m_batch.get(), box, { 1.0f, 1.0f, 1.0f, 1.0f });

        box = Debug::BoundingBox{ { 20.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } };
        Debug::draw(m_batch.get(), box, { 1.0f, 1.0f, 1.0f, 1.0f });
    }
#endif

    Debug::draw_grid(m_batch.get(), float4(100.0f, 0.0f, 0.0f, 0.0f), float4(0.0f, 0.0f, 100.0f, 0.0f), float4(0.0f, 0.0f, 0.0f, 0.0f), 10, 10, float4(1.0f, 1.0f, 1.0f, 0.5f));

    // Draw axis
    Debug::draw_ray(m_batch.get(), float4(0.0f), float4(1.0f, 0.0f, 0.0f, 0.0f), true, float4(1.0f, 0.0f, 0.0f, 1.0f));
    Debug::draw_ray(m_batch.get(), float4(0.0f), float4(0.0f, 1.0f, 0.0f, 0.0f), true, float4(0.0f, 1.0f, 0.0f, 1.0f));
    Debug::draw_ray(m_batch.get(), float4(0.0f), float4(0.0f, 0.0f, 1.0f, 0.0f), true, float4(0.0f, 0.0f, 1.0f, 1.0f));

    // Visualize camera frustums
    {
        std::vector<float4> colors = {
            float4(1.0f, 0.0f, 0.0f, 1.0f),
            float4(0.0f, 1.0f, 0.0f, 1.0f),
            float4(0.0f, 0.0f, 1.0f, 1.0f),
            float4(1.0f, 0.0f, 1.0f, 1.0f),
            float4(1.0f, 1.0f, 0.0f, 1.0f),
            float4(0.0f, 1.0f, 1.0f, 1.0f)
        };
        for (u32 i = 0; i < frame.cameras.size(); ++i)
        {
            if (i != frame.active_camera)
            {
                Math::Frustum frustum = m_renderer->get_frustum_world(frame, i);
                float4 color = colors[i % colors.size()];
                Debug::draw_frustum(m_batch.get(), frustum.m_corners, color);

                // Draw normals
                for (u32 plane = 0; plane < frustum.m_planes.size(); ++plane)
                {
                    Debug::draw_ray(m_batch.get(), frustum.m_planes[plane].center, float4(frustum.m_planes[plane].normal, 1.0f), true, color);
                }
            }
        }
    }

    if (frame.debug.show_shadow_debug && !frame.cameras.empty())
    {
        if (frame.active_camera != 0)
        {
            std::vector<float4> colors = {
                float4(1.0f, 0.0f, 0.0f, 1.0f),
                float4(0.0f, 1.0f, 0.0f, 1.0f),
                float4(0.0f, 0.0f, 1.0f, 1.0f),
                float4(1.0f, 0.0f, 1.0f, 1.0f),
                float4(1.0f, 1.0f, 0.0f, 1.0f),
                float4(0.0f, 1.0f, 1.0f, 1.0f)
            };
            u32 num_cascades = MAX_CASCADES;
            for (u32 i = 0; i < num_cascades; ++i)
            {
                Math::Frustum frustum = m_renderer->get_cascade_frustum(frame.cameras[0], i, num_cascades);
                Debug::draw_frustum(m_batch.get(), frustum.m_corners, colors[i % colors.size()]);

                // Find the world space min/ max for each cascade
                float4 min = frustum.m_corners[0];
                float4 max = frustum.m_corners[0];
                for (u32 j = 1; j < frustum.m_corners.size(); ++j)
                {
                    min = hlslpp::min(frustum.m_corners[j], min);
                    max = hlslpp::max(frustum.m_corners[j], max);
                }

                // Visualize the bounding box in world space of our cascades
                float3 center = ((max + min) / 2.0f).xyz;
                float3 extents = ((max - min) / 2.0f).xyz;

                float4 cascade_color = colors[i % colors.size()];
                float3 const cascade_box_center = center;

                auto box = Debug::BoundingBox{ cascade_box_center, extents };
                Debug::draw(m_batch.get(), box, cascade_color);

                {
                    RenderWorldCamera const* camera = &frame.cameras[0];
                    f32 n = camera->get_near();
                    f32 f = camera->get_far();

                    hlslpp::projection p = hlslpp::projection(hlslpp::frustum(1, 1, n, f), hlslpp::zclip::zero);

                    float4x4 proj = hlslpp::inverse(float4x4::orthographic(p));

                    center = float3(0.0f, 0.0f, 0.0f);
                    center = hlslpp::mul(float4(center, 1.0f), proj).xyz;

                    float4x4 inv_view = hlslpp::inverse(camera->get_view());
                    center = hlslpp::mul(float4(center, 1.0f), inv_view).xyz;

                    Debug::BoundingSphere sphere{ cascade_box_center, 1.0f };
                    Debug::draw(m_batch.get(), sphere, cascade_color);
                }
            }
        }

        if (!frame.lights.empty())
        {
            RenderWorldLight const* light = &frame.lights[0];
            static const float4 c_basic_cascade = float4(1.0f, 1.0f, 0.0f, 1.0f);

            static u32 s_visualize_cascade = 0;
            if (frame.debug.enable_shadow_rendering)
            {
                CascadeInfo const& info = light->get_cascade(s_visualize_cascade);
                Math::Frustum f = Math::Frustum::from_vp(info.vp);
                Debug::draw_frustum(m_batch.get(), f.m_corners, c_basic_cascade);

                float3 center = hlslpp::mul(float4(0.0f, 0.0f, 0.0f, 1.0f), hlslpp::inverse(info.vp)).xyz;
                Debug::draw_ray(m_batch.get(), float4(center.xyz, 1.0f), light->get_view_direction(), true, c_basic_cascade);

                float3 cascade_center = light->get_cascade(s_visualize_cascade).center;
                auto box = Debug::BoundingBox{ cascade_center, float3(1.0f, 1.0f, 1.0f) };
                Debug::draw(m_batch.get(), box);
            }
        }
    }

    m_batch->end();

    float4x4 const view_proj = hlslpp::mul(camera->get_view(), camera->get_proj());
    m_batch->flush(ctx, view_proj, m_renderer->get_hdr_target_formats(), true);
}

void RendererDebugTool::release(FrameResources& frame)
{
    if (m_batch)
    {
        m_batch->release(frame);
    }
}

void RendererDebugTool::render_shader_tool()
{
    static bool s_open = false;
    if (s_open)
    {
        if (ImGui::Begin("Shaders", &s_open))
        {
            ImGui::BeginTable("##ShaderTable", 2);
            ImGui::TableSetupScrollFreeze(0, 1); // Make row always visible
            ImGui::TableSetupColumn("Path");
            ImGui::TableSetupColumn("Button");
            ImGui::TableHeadersRow();

            auto shaders = ShaderCache::instance()->snapshot();
            for (auto const& it : shaders)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%s", it.first.path.c_str());

                ImGui::TableNextColumn();
                ImGui::PushID(it.first.path.c_str());
                if (ImGui::Button("Build"))
                {
                    GameEngine::instance()->reload_all_shaders();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::End();
    }
}

void RendererDebugTool::render_debug_tool()
{
    if (ImGui::Begin("RendererDebug"), m_is_open)
    {
        ImGui::Checkbox("Enable Shadow Rendering", &Graphics::g_enable_shadow_rendering);
        ImGui::Checkbox("CSM0", &Graphics::g_enable_csm0);
        ImGui::Checkbox("CSM1", &Graphics::g_enable_csm1);
        ImGui::Checkbox("CSM2", &Graphics::g_enable_csm2);
        ImGui::Checkbox("CSM3", &Graphics::g_enable_csm3);

        ImGui::Checkbox("Enable Shadow Debug", &m_show_shadow_debug);

        if (ImGui::TreeNode("Shadow Bias"))
        {
            ShadowBiasSettings& bias = s_shadow_bias;
            ImGui::DragInt("Depth Bias", &bias.depth_bias, 10.0f, 0, 100000);
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Constant raster bias. With D32_FLOAT one unit is 2^(exponent(depth) - 23).");
            }
            ImGui::DragFloat("Slope Scaled Depth Bias", &bias.slope_scaled_depth_bias, 0.05f, 0.0f, 10.0f, "%.2f");
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Raster bias per unit of caster depth change per shadow texel. Fixes acne on sloped surfaces.");
            }
            ImGui::DragFloat("Depth Bias Clamp", &bias.depth_bias_clamp, 0.0001f, 0.0f, 0.1f, "%.4f");
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Max raster bias in normalized depth (0 = no clamp). Limits peter-panning at grazing angles.");
            }
            ImGui::DragFloat("Normal Offset (texels)", &bias.normal_offset, 0.05f, 0.0f, 10.0f, "%.2f");
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Moves the receiver along its normal by this many shadow texels of its cascade.");
            }

            int cull_mode = static_cast<int>(bias.cull_mode);
            if (ImGui::Combo("Caster Cull Mode", &cull_mode, "Back\0Front\0None\0"))
            {
                bias.cull_mode = static_cast<ShadowBiasSettings::CullMode>(cull_mode);
            }

            if (ImGui::Button("Reset"))
            {
                bias = {};
            }
            ImGui::TreePop();
        }
        ImGui::Checkbox("Force All Visible", &s_force_all_visible);

        // Main thread: only touches the RenderWorld, the renderer sees the change in the next RenderFrame
        if (ImGui::Button("Toggle Debug Cam"))
        {
            m_active_cam = (m_active_cam == 0) ? 1 : 0;

            auto world = GameEngine::instance()->get_render_world();
            if (m_active_cam >= world->get_cameras().size())
            {
                std::shared_ptr<RenderWorldCamera> cam = world->create_camera();

                // Copy the view camera
                RenderWorldCamera const& ref = *world->get_view_camera().get();
                RenderWorldCamera& out = *cam;
                out = ref;
            }
            world->set_active_camera(m_active_cam);
        }

        ImGui::Text("Active Camera: %d", m_active_cam);
        ImGui::Text("Draws: %d", m_renderer->get_stats().n_draws);
        ImGui::Text("Primitives: %d", m_renderer->get_stats().n_primitives);

        // ImVec2 current_size = ImGui::GetContentRegionAvail();
        // for (u32 i = 0; i < MAX_CASCADES; ++i)
        //{
        //	ImGui::Image(m_renderer->m_debug_shadow_map_srv[i].Get(), { 150, 150 });
        //	if (i != MAX_CASCADES - 1)
        //		ImGui::SameLine();
        // }

        // ImGui::Image(m_renderer->m_output_depth_srv, { 150, 150 });
    }
    ImGui::End();
}

} // namespace Graphics
