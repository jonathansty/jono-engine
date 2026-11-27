#pragma once

#include "AbstractGame.h"
#include "framework/World.h"
#include "graphics/Graphics.h"

class OrbitCamera;
class FreeCam;

class SceneViewer final : public AbstractGame
{
    CLASS(SceneViewer, AbstractGame);

public:
    SceneViewer();
    SceneViewer(std::string const& path);
    ~SceneViewer();

    void configure_engine(EngineCfg& engine_settings) override;
    void configure_game(GameCfg& game_settings) override;
    void on_startup() override;

    void open_scene(const char* path);

    void on_shutdown() override;

#if FEATURE_D2D
    void on_paint_2d(Graphics::D2DRenderContext& ctx) override;
#endif
    void on_update(f64 delta_time) override;
    void on_debug_ui() override;

private:
    void open_file();
    void rebuild_all_shaders();

    bool load_world(const char* path);
    void save_world(const char* path);

    void swap_model(const char* path);

    // Initial scene path to view
    std::string m_scene_path;

    // World to store our scene data in
    std::shared_ptr<Framework::World> m_world;
    std::shared_ptr<RenderWorldLight> m_sun_light;
    std::shared_ptr<RenderWorldInstance> m_current_model;

    // Orbit camera behaviour
    s32 m_camera_type = 0;
    OrbitCamera* m_orbit_camera = nullptr;
    FreeCam* m_free_camera = nullptr;

    Framework::EntityDebugOverlay* m_entity_overlay = nullptr;

    float m_light_t = 0.0f;

    void create_camera(std::shared_ptr<RenderWorld> render_world);
};
