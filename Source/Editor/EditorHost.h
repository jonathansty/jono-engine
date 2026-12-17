#pragma once

#include "ContentBrowser.h"
#include "EditorCameraController.h"
#include "SceneOutliner.h"
#include "TransformGizmo.h"
#include "Engine/IEditorHost.h"

#include <string>

enum class EditorPlayState : u8
{
    Edit,
    Play,
    Paused
};

class EditorHost final : public IEditorHost
{
public:
    explicit EditorHost(std::string default_scene_path = "res:/Scenes/default.scene");
    ~EditorHost() override = default;

    EditorHost(EditorHost const&) = delete;
    EditorHost& operator=(EditorHost const&) = delete;

    void on_startup(GameEngine& engine) override;
    void on_shutdown(GameEngine& engine) override;
    void on_update(GameEngine& engine, f64 dt) override;
    void on_build_ui(GameEngine& engine) override;

    bool should_step_simulation() const override { return m_play_state == EditorPlayState::Play; }
    bool consume_step_request() override;

    EditorPlayState get_play_state() const { return m_play_state; }
    ContentBrowser& get_content_browser() { return m_content_browser; }
    SceneOutliner& get_scene_outliner() { return m_scene_outliner; }

    void enter_play_mode(GameEngine& engine);
    void toggle_pause();
    void request_step();
    void stop_play_mode(GameEngine& engine);

    bool load_scene(GameEngine& engine, std::string const& resource_path);
    void new_scene(GameEngine& engine);
    void insert_nested_scene(GameEngine& engine, std::string const& resource_path);
    void spawn_model_in_scene(GameEngine& engine, std::string const& resource_path);
    void set_test_switch_scene(std::string resource_path) { m_test_switch_scene_path = std::move(resource_path); }

private:
    void build_menu_bar(GameEngine& engine);
    void build_play_toolbar(GameEngine& engine);
    void build_viewport(GameEngine& engine, ImGuiID* dock_id);
    bool build_viewport_toolbar(GameEngine& engine, ImVec2 vp_min);
    void build_viewport_stats_hud(GameEngine& engine, ImVec2 vp_min, ImVec2 vp_size);
    void build_render_debug_panel(GameEngine& engine, ImGuiID* dock_id);

    // Click-to-select in the viewport: issues pick requests on click and applies the delayed results.
    void update_viewport_pick(GameEngine& engine, ImVec2 screen_pos, bool can_pick);
    // Moves the editor camera so the selected entity (and its children) fills the viewport.
    void focus_selection(GameEngine& engine);
    Framework::EntityHandle find_entity_by_object_id(GameEngine& engine, u32 object_id) const;

    // Tells the renderer which object to outline (the selected entity's model), or 0 for none.
    void update_selection_outline(GameEngine& engine) const;

    std::string m_default_scene_path;
    std::string m_play_snapshot_yaml;
    std::string m_test_switch_scene_path;
    u32 m_test_frame_counter = 0;

    EditorPlayState m_play_state = EditorPlayState::Edit;
    bool m_step_requested = false;

    ContentBrowser m_content_browser;
    EditorCameraController m_camera;
    SceneOutliner m_scene_outliner;
    TransformGizmo m_gizmo;

    bool m_show_viewport = true;
    bool m_show_viewport_stats = true;
    bool m_show_render_debug = true;
    bool m_show_implot_demo = false;

    ImVec2 m_last_vp_size{};
    ImVec2 m_last_vp_pos{};

    // Viewport picking state. A click is a left press + release that moved less than a few pixels,
    // because a left drag orbits the camera.
    bool m_pick_press_valid = false;
    ImVec2 m_pick_press_pos{};
    u32 m_next_pick_request_id = 1;
    u32 m_pending_pick_request_id = 0; // 0 = no pick in flight
};
