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

    void ConfigureEngine(EngineCfg& engine_settings) override;
    void ConfigureGame(GameCfg& game_settings) override;
    void OnStartup() override;

    void open_scene(const char* path);

    void OnShutdown() override;

#if FEATURE_D2D
    void OnPaint2D(Graphics::D2DRenderContext& ctx) override;
#endif
    void OnUpdate(double delta_time) override;
    void OnDebugUI() override;

private:
    void open_file();
    void rebuild_all_shaders();

    bool load_world(const char* path);
    void save_world(const char* path);

    void swap_model(const char* path);

    // Initial scene path to view
    std::string m_scene_path;

    // World to store our scene data in
    std::shared_ptr<framework::World> m_world;
    std::shared_ptr<RenderWorldLight> m_sun_light;
    std::shared_ptr<RenderWorldInstance> m_current_model;

    // Orbit camera behaviour
    s32 m_camera_type = 0;
    OrbitCamera* m_orbit_camera = nullptr;
    FreeCam* m_free_camera = nullptr;

    framework::EntityDebugOverlay* m_entity_overlay = nullptr;

    float m_light_t = 0.0f;

    void create_camera(std::shared_ptr<RenderWorld> render_world);
};
