#include "sceneviewer.pch.h"

#include "SceneViewer.h"
#include "Engine/GameEngine.h"

#include "Engine/core/MaterialResource.h"
#include "Engine/core/ModelResource.h"
#include "Engine/core/SceneManager.h"
#include "Engine/core/TextureResource.h"

#include "Engine/graphics/ShaderCache.h"

#include "Components.h"
#include "Engine/core/Material.h"
#include "Engine/graphics/Graphics.h"
#include "framework/framework.h"
#include "graphics/Graphics.h"
#include "InputManager.h"
#include "Overlays.h"
#include "Parsing/Yaml.h"

#include "FreeCam.h"
#include "OrbitCamera.h"

using Framework::Component;
using Framework::Entity;

using hlslpp::float4;
using hlslpp::float4x4;

struct DebugVisualizeMode
{
    enum Enum
    {
        Default = 0,
        Albedo = 1,
        Roughness = 2,
        Metalness = 3,
        TangentNormals = 4,
        AO = 5,
        WorldNormals = 6
    };
};

// extern int g_DebugMode;

REGISTER_TYPE("/Types/Games/SceneViewer", SceneViewer);
SERIALIZE_FN(SceneViewer) {}

SceneViewer::SceneViewer()
  : m_light_t(0.0f)
  , m_orbit_camera(nullptr)
  , m_free_camera(nullptr)
  , m_entity_overlay(nullptr)
{
}

SceneViewer::~SceneViewer()
{
}

void SceneViewer::configure_engine(EngineCfg& engine_settings)
{
    AbstractGame::configure_engine(engine_settings);
}

void SceneViewer::configure_game(GameCfg& game_settings)
{
    AbstractGame::configure_game(game_settings);

    game_settings.fullscreen_mode = GameCfg::FullScreenMode::Windowed;
    game_settings.window_width = 1920;
    game_settings.window_height = 1080;
}

void SceneViewer::on_startup()
{
    using namespace Framework;

    AbstractGame::on_startup();

    GameEngine* ge = get_game_engine();
    InputManager* im = get_input_manager();

    im->set_cursor_visible(false);

    m_world = ge->get_world();

    create_camera(ge->get_render_world());
}

void SceneViewer::on_shutdown()
{
    AbstractGame::on_shutdown();

    delete m_orbit_camera;
    m_orbit_camera = nullptr;

    delete m_free_camera;
    m_free_camera = nullptr;
}

#if FEATURE_D2D
void SceneViewer::on_paint_2d(Graphics::D2DRenderContext& ctx)
{
    AbstractGame::on_paint_2d(ctx);
}
#endif

static int* s_data = nullptr;

void SceneViewer::on_update(f64 delta_time)
{
    AbstractGame::on_update(delta_time);

    f32 f32_dt = (f32)delta_time;
    InputManager* input_manager = get_global_context()->m_input_manager;

    float2 mouse_delta = float2(input_manager->get_mouse_delta());

    if (input_manager->is_key_pressed(KeyCode::Up))
    {
        m_light_t += 0.5f;
    }
    if (input_manager->is_key_pressed(KeyCode::Down))
    {
        m_light_t -= 0.5f;
    }

    if (m_orbit_camera)
    {
        if (m_camera_type == 0)
        {
            m_orbit_camera->tick(delta_time);
        }
        else
        {
            m_free_camera->tick(delta_time);
        }
    }

    bool has_viewport_focus = get_game_engine()->is_viewport_focused();
    if (has_viewport_focus)
    {
        // rotate light
        if (input_manager->is_mouse_button_down(2))
        {
            m_light_t -= mouse_delta.x * f32_dt * 0.5f;
        }
    }

    std::shared_ptr<RenderWorld> world = get_game_engine()->get_render_world();
    auto camera = world->get_view_camera();

    SceneManager* sm = get_game_engine()->get_scene_manager();
    if (RenderWorldLightRef sun_light = sm ? sm->get_primary_directional_light() : nullptr; sun_light)
    {
        constexpr float c_radius = 10.0f;

        float4x4 m = float4x4::look_at(float3{ c_radius * sin(m_light_t), 5.0f, c_radius * cos(m_light_t) }, { 0.0f, 0.0f, 0.0f }, Math::c_up);
        sun_light->set_view(m);
    }

    if (m_world)
    {
        m_world->update((f32)delta_time);
    }
}

void SceneViewer::on_debug_ui()
{
    static bool s_open = true;

    ImGuiID property_dock_id = get_global_context()->m_engine->get_property_dock_id();
    if (property_dock_id)
    {
        ImGui::SetNextWindowDockID(property_dock_id, ImGuiCond_Once);
    }

    ImGui::Begin("Viewer", &s_open);

    const char* cameras[] = {
        "Orbit",
        "Free"
    };
    ImGui::Combo("Camera", &m_camera_type, cameras, int(std::size(cameras)));

    ImGui::Text("Light: %.2f", m_light_t);

    const char* items[] = {
        "Default",
        "(Input) Base Color",
        "(Input) Roughness",
        "(Input) Metalness",
        "(Input) Normals", // 4
        "(Input) AO", // 5
        "(Input) Normals (World)", // 6
        "(Input) Vertex Colours", // 7
        "(Input) UV", // 8
        "Lighting", // 9
        "ForwardPlusDebug" // 10
    };

    extern int g_debug_mode;
    ImGui::Combo("Debug Mode", &g_debug_mode, items, static_cast<int>(std::size(items)));

    if (ImGui::CollapsingHeader("Model Info"))
    {
        if (m_current_model)
        {
            MaterialInstance* inst = m_current_model->get_material_instance(0);
            if (inst)
            {
                static float s_col[3] = { 1.0f, 1.0f, 1.0f };
                if (ImGui::ColorPicker3("Color", s_col))
                {
                    inst->set_param_float3("Albedo", { s_col[0], s_col[1], s_col[2] });
                }

                static f32 s_roughness = 0.25f;
                if (ImGui::SliderFloat("Roughness", &s_roughness, 0.001f, 1.0f))
                {
                    inst->set_param_float("Roughness", s_roughness);
                }

                static f32 s_metalness = 0.25f;
                if (ImGui::SliderFloat("Metalness", &s_metalness, 0.001f, 1.0f))
                {
                    inst->set_param_float("Metalness", s_metalness);
                }
            }
        }
    }

    if (ImGui::CollapsingHeader("Lighting"))
    {
        SceneManager* sm = get_game_engine()->get_scene_manager();
        if (RenderWorldLightRef sun_light = sm ? sm->get_primary_directional_light() : nullptr; sun_light)
        {
            static float s_intensity = 1.0f;
            static float s_col[3] = { 1.0f, 1.0f, 1.0f };
            bool refresh = false;
            refresh |= ImGui::SliderFloat("Intensity", &s_intensity, 0.0f, 10.0f);
            refresh |= ImGui::ColorPicker3("Color", s_col);

            if (refresh)
            {
                sun_light->set_colour(float3(s_col[0] * s_intensity, s_col[1] * s_intensity, s_col[2] * s_intensity));
            }
        }
    }

    ImGui::End();
}

void SceneViewer::swap_model(const char* path)
{
    GameEngine::instance()->get_render_world()->remove_instance(m_current_model);

    m_current_model = GameEngine::instance()->get_render_world()->create_instance(float4x4::identity(), path);
    m_current_model->set_dynamic_material(0, std::make_unique<MaterialInstance>());
}

void SceneViewer::create_camera(std::shared_ptr<RenderWorld> render_world)
{
    ImVec2 size = GameEngine::instance()->get_viewport_size();
    const float aspect = (float)size.x / (float)size.y;
    const float near_plane = 0.5f;
    const float far_plane = 250.0f;

    // Create Cam 1
    auto rw_cam = render_world->create_camera();
    RenderWorldCamera::CameraSettings settings{};
    settings.aspect = aspect;
    settings.far_clip = far_plane;
    settings.near_clip = near_plane;
    settings.fov = hlslpp::radians(float1(45.0f)); // 45 deg fov
    settings.projection_type = RenderWorldCamera::Projection::Perspective;
    rw_cam->set_settings(settings);
    rw_cam->set_view(float4x4::translation(0.0f, 0.0f, -2.0f));

    // Copy our cam into debug cam
    auto new_cam = render_world->create_camera();
    settings.far_clip = 500.0f;
    new_cam->set_settings(settings);

    delete m_orbit_camera;
    delete m_free_camera;
    m_camera_type = 0;
    m_orbit_camera = JONO_NEW(OrbitCamera, render_world);
    m_free_camera = JONO_NEW(FreeCam, render_world);
}
