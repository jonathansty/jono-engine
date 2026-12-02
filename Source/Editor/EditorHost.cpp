#include "editor.pch.h"
#include "EditorHost.h"

#include <imgui_internal.h>
#include <implot.h>

#include <limits>

#include "TypeInspector.h"
#include "DebugLog.h"
#include "Engine/GameEngine.h"
#include "Engine/Debug/MetricsOverlay.h"
#include "Engine/InputManager.h"
#include "Engine/core/ModelResource.h"
#include "Engine/core/SceneManager.h"
#include "Engine/core/TextureResource.h"
#include "Engine/framework/CoreComponents.h"
#include "Engine/framework/Entity.h"

namespace
{

class EditorSceneAssetHandler final : public IContentAssetHandler
{
public:
    EditorSceneAssetHandler(GameEngine* engine, EditorHost* host)
      : m_engine(engine)
      , m_host(host)
    {
    }

    bool can_handle(ContentEntry const& entry) const override
    {
        return !entry.is_directory && entry.asset_type == AssetType::Scene;
    }

    s32 get_priority() const override { return 20; }

    bool on_open(ContentActionContext const& ctx) override
    {
        return m_host->load_scene(*m_engine, ctx.primary_entry.resource_path);
    }

    void gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const override
    {
        out_actions.push_back(ContentContextMenuAction{
            .id = "editor.scene.load",
            .label = "Load Scene",
            .shortcut = {},
            .category = {},
            .can_execute = nullptr,
            .execute = [engine = m_engine, host = m_host](ContentActionContext const& action_ctx)
            {
                host->load_scene(*engine, action_ctx.primary_entry.resource_path);
            }
        });
        out_actions.push_back(ContentContextMenuAction{
            .id = "editor.scene.insert_nested",
            .label = "Insert as Nested Scene",
            .shortcut = {},
            .category = {},
            .can_execute = nullptr,
            .execute = [engine = m_engine, host = m_host](ContentActionContext const& action_ctx)
            {
                host->insert_nested_scene(*engine, action_ctx.primary_entry.resource_path);
            }
        });
    }

private:
    GameEngine* m_engine = nullptr;
    EditorHost* m_host = nullptr;
};

class EditorModelAssetHandler final : public IContentAssetHandler
{
public:
    EditorModelAssetHandler(GameEngine* engine, EditorHost* host)
      : m_engine(engine)
      , m_host(host)
    {
    }

    bool can_handle(ContentEntry const& entry) const override
    {
        return !entry.is_directory && entry.asset_type == AssetType::Model;
    }

    s32 get_priority() const override { return 20; }

    bool on_open(ContentActionContext const& ctx) override
    {
        m_host->spawn_model_in_scene(*m_engine, ctx.primary_entry.resource_path);
        return true;
    }

    void gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const override
    {
        out_actions.push_back(ContentContextMenuAction{
            .id = "editor.model.place",
            .label = "Place in Scene",
            .shortcut = {},
            .category = {},
            .can_execute = nullptr,
            .execute = [engine = m_engine, host = m_host](ContentActionContext const& action_ctx)
            {
                host->spawn_model_in_scene(*engine, action_ctx.primary_entry.resource_path);
            }
        });
    }

private:
    GameEngine* m_engine = nullptr;
    EditorHost* m_host = nullptr;
};

} // namespace

EditorHost::EditorHost(std::string default_scene_path)
  : m_default_scene_path(std::move(default_scene_path))
{
}

void EditorHost::on_startup(GameEngine& engine)
{
    if (engine.get_io())
    {
        m_content_browser.init(engine.get_io()->get_mount_root());
    }

    m_content_browser.get_handler_registry().register_handler(std::make_shared<EditorSceneAssetHandler>(&engine, this));
    m_content_browser.get_handler_registry().register_handler(std::make_shared<EditorModelAssetHandler>(&engine, this));

    if (engine.get_overlay_manager())
    {
        engine.get_overlay_manager()->register_overlay(new TypeRegistryOverlay());
    }

    if (!m_default_scene_path.empty() && engine.get_io() && engine.get_io()->exists(m_default_scene_path.c_str()))
    {
        if (SceneManager* sm = engine.get_scene_manager(); sm && sm->get_current_scene_path().empty())
        {
            load_scene(engine, m_default_scene_path);
        }
    }

    m_camera.ensure_camera(engine.get_render_world());
}

bool EditorHost::load_scene(GameEngine& engine, std::string const& resource_path)
{
    SceneManager* sm = engine.get_scene_manager();
    if (!sm)
    {
        return false;
    }

    if (m_play_state != EditorPlayState::Edit)
    {
        stop_play_mode(engine);
    }

    m_scene_outliner.set_selected({});
    bool const loaded = sm->load_scene(resource_path);
    m_camera.ensure_camera(engine.get_render_world());
    return loaded;
}

void EditorHost::new_scene(GameEngine& engine)
{
    if (m_play_state != EditorPlayState::Edit)
    {
        stop_play_mode(engine);
    }

    m_scene_outliner.set_selected({});
    if (SceneManager* sm = engine.get_scene_manager(); sm)
    {
        sm->new_scene();
    }
    m_camera.ensure_camera(engine.get_render_world());
}

void EditorHost::insert_nested_scene(GameEngine& engine, std::string const& resource_path)
{
    if (SceneManager* sm = engine.get_scene_manager(); sm)
    {
        Framework::EntityHandle const parent = m_scene_outliner.get_selected();
        Framework::EntityHandle const inserted = sm->insert_nested_scene(resource_path, parent);
        if (inserted.is_valid())
        {
            m_scene_outliner.set_selected(inserted);
        }
    }
}

void EditorHost::on_shutdown(GameEngine& engine)
{
    m_play_snapshot_yaml.clear();
}

void EditorHost::on_update(GameEngine& engine, f64 dt)
{
    InputManager* input = get_global_context()->m_input_manager;
    if (input && !ImGui::GetIO().WantTextInput)
    {
        if (input->is_key_down(KeyCode::LControl) && input->is_key_pressed(KeyCode::S))
        {
            if (SceneManager* sm = engine.get_scene_manager(); sm && !sm->get_current_scene_path().empty())
            {
                sm->save_scene(sm->get_current_scene_path());
            }
        }
        if (input->is_key_down(KeyCode::LControl) && input->is_key_pressed(KeyCode::R))
        {
            engine.reload_all_shaders();
        }
    }

    // Drive editor camera when in Edit or Paused mode (unless user is dragging a transform gizmo)
    if (m_play_state != EditorPlayState::Play)
    {
        if (m_scene_outliner.consume_focus_request())
        {
            focus_selection(engine);
        }

        // Always tick so a focus animation keeps playing; only take input when the mouse isn't on the gizmo.
        m_camera.tick(engine.get_render_world(), dt, !m_gizmo.is_using() && !m_gizmo.is_hovered());

        // Sync transforms and flush entity deletions while paused/editing
        if (std::shared_ptr<Framework::World> world = engine.get_world(); world)
        {
            world->update(0.0f);
        }
    }
}

bool EditorHost::consume_step_request()
{
    if (m_step_requested)
    {
        m_step_requested = false;
        return true;
    }
    return false;
}

void EditorHost::enter_play_mode(GameEngine& engine)
{
    if (m_play_state == EditorPlayState::Play)
    {
        return;
    }

    if (m_play_state == EditorPlayState::Edit)
    {
        if (SceneManager* sm = engine.get_scene_manager(); sm)
        {
            m_play_snapshot_yaml = sm->serialize_to_string();
        }
    }

    m_play_state = EditorPlayState::Play;
    LOG_INFO(System, "Editor: Entered Play mode.");
}

void EditorHost::toggle_pause()
{
    if (m_play_state == EditorPlayState::Play)
    {
        m_play_state = EditorPlayState::Paused;
        LOG_INFO(System, "Editor: Paused.");
    }
    else if (m_play_state == EditorPlayState::Paused)
    {
        m_play_state = EditorPlayState::Play;
        LOG_INFO(System, "Editor: Resumed.");
    }
}

void EditorHost::request_step()
{
    if (m_play_state == EditorPlayState::Paused)
    {
        m_step_requested = true;
    }
}

void EditorHost::stop_play_mode(GameEngine& engine)
{
    if (m_play_state == EditorPlayState::Edit)
    {
        return;
    }

    m_play_state = EditorPlayState::Edit;
    m_step_requested = false;

    if (!m_play_snapshot_yaml.empty())
    {
        if (SceneManager* sm = engine.get_scene_manager(); sm)
        {
            sm->deserialize_from_string(m_play_snapshot_yaml);
        }
        m_play_snapshot_yaml.clear();
        m_camera.ensure_camera(engine.get_render_world());
    }

    LOG_INFO(System, "Editor: Stopped Play mode and restored scene.");
}

void EditorHost::spawn_model_in_scene(GameEngine& engine, std::string const& resource_path)
{
    std::shared_ptr<Framework::World> world = engine.get_world();
    if (!world)
    {
        return;
    }

    auto const u8_stem = std::filesystem::path(resource_path).stem().u8string();
    std::string const name(u8_stem.begin(), u8_stem.end());
    Framework::EntityHandle handle = world->create_entity();
    handle->set_name(name.empty() ? "Model" : name);
    world->attach_to_root(handle);

    auto* comp = handle->create_component<Framework::ModelComponent>();
    comp->set_model_path(resource_path);

    m_scene_outliner.set_selected(handle);
    if (SceneManager* sm = engine.get_scene_manager(); sm)
    {
        sm->mark_dirty();
    }
    LOG_INFO(System, "Editor: Placed '{}' in scene.", resource_path);
}

void EditorHost::on_build_ui(GameEngine& engine)
{
    MEMORY_TAG(MemoryCategory::Debug);

    static ImGuiID s_viewport_dock_id = 0;
    static ImGuiID s_property_dock_id = 0;
    static ImGuiID s_outliner_dock_id = 0;
    static ImGuiID s_debug_log_dock_id = 0;
    static ImGuiID s_dock_space_id = ImGui::GetID("Dockspace##Root");

    ImGuiWindowFlags window_flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    {
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
        window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
    }

    ImGui::Begin("RootWindow##Root", nullptr, window_flags);
    ImGui::PopStyleVar(3);

    if (ImGui::DockBuilderGetNode(s_dock_space_id) == nullptr)
    {
        ImGui::DockBuilderRemoveNode(s_dock_space_id);
        ImGui::DockBuilderAddNode(s_dock_space_id, static_cast<u32>(ImGuiDockNodeFlags_DockSpace) | static_cast<u32>(ImGuiDockNodeFlags_PassthruCentralNode));
        ImGui::DockBuilderSetNodeSize(s_dock_space_id, viewport->Size);

        ImGuiID dock_main = s_dock_space_id;
        s_debug_log_dock_id = ImGui::DockBuilderSplitNode(dock_main, ImGuiDir_Down, 0.25f, nullptr, &dock_main);
        s_property_dock_id = ImGui::DockBuilderSplitNode(dock_main, ImGuiDir_Right, 0.24f, nullptr, &dock_main);
        s_outliner_dock_id = ImGui::DockBuilderSplitNode(dock_main, ImGuiDir_Left, 0.18f, nullptr, &dock_main);
        s_viewport_dock_id = dock_main;

        engine.set_property_dock_id(s_property_dock_id);
        ImGui::DockBuilderFinish(dock_main);
    }
    ImGui::DockSpace(s_dock_space_id);

    build_menu_bar(engine);
    build_viewport(engine, &s_viewport_dock_id);
    if (m_scene_outliner.render(engine.get_world(), &s_outliner_dock_id, &s_property_dock_id))
    {
        if (SceneManager* sm = engine.get_scene_manager(); sm && m_play_state == EditorPlayState::Edit)
        {
            sm->mark_dirty();
        }
    }
    build_render_debug_panel(engine, &s_property_dock_id);

    if (DebugLog::s_show)
    {
        DebugLog::build(&s_debug_log_dock_id);
    }
    if (m_content_browser.is_open())
    {
        m_content_browser.render(&s_debug_log_dock_id);
    }

    if (m_show_implot_demo)
    {
        ImPlot::ShowDemoWindow(&m_show_implot_demo);
    }

    // Automated smoke-test hook: trigger a mid-UI scene switch via ContentBrowser handler
    if (!m_test_switch_scene_path.empty())
    {
        ++m_test_frame_counter;
        if (m_test_frame_counter == 15)
        {
            std::string const target = m_test_switch_scene_path;
            m_test_switch_scene_path.clear();
            LOG_INFO(System, "[SmokeTest] Switching scene via ContentBrowser to '{}'", target);
            m_content_browser.open_resource_path(target);
            ASSERTMSG(engine.get_render_world() && engine.get_render_world()->get_view_camera() != nullptr,
                "RenderWorld has no active view camera after scene switch!");
        }
    }

    // Guarantee a valid view camera exists in RenderWorld before syncing to the graphics thread.
    m_camera.ensure_camera(engine.get_render_world());

    ImGui::End();
}

void EditorHost::build_menu_bar(GameEngine& engine)
{
    if (!ImGui::BeginMenuBar())
    {
        return;
    }

    if (ImGui::BeginMenu("File"))
    {
        SceneManager* sm = engine.get_scene_manager();
        if (ImGui::MenuItem("New Scene"))
        {
            new_scene(engine);
        }
        if (ImGui::MenuItem("Open Scene...", "Ctrl+O"))
        {
            std::string const path = engine.get_io()->open_file_dialog("Scene File (*.scene)\0*.scene\0All Files (*.*)\0*.*\0", "res:/Scenes");
            if (!path.empty())
            {
                load_scene(engine, engine.get_io()->to_resource_path(path));
            }
        }
        if (ImGui::MenuItem("Reload Scene"))
        {
            if (sm && !sm->get_current_scene_path().empty())
            {
                load_scene(engine, sm->get_current_scene_path());
            }
        }
        ImGui::Separator();
        bool const has_path = sm && !sm->get_current_scene_path().empty();
        if (ImGui::MenuItem("Save Scene", "Ctrl+S", false, has_path))
        {
            sm->save_scene(sm->get_current_scene_path());
        }
        if (ImGui::MenuItem("Save Scene As..."))
        {
            std::string const path = engine.get_io()->save_file_dialog("Scene File (*.scene)\0*.scene\0All Files (*.*)\0*.*\0", "scene", "res:/Scenes");
            if (!path.empty() && sm)
            {
                sm->save_scene(engine.get_io()->to_resource_path(path));
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Reload Shaders", "Ctrl+R"))
        {
            engine.reload_all_shaders();
        }
        ImGui::EndMenu();
    }

    engine.invoke_game_menu_callback(GameEngine::BuildMenuOrder::First);

    if (ImGui::BeginMenu("Windows"))
    {
        if (ImGui::MenuItem("Viewport", nullptr, m_show_viewport))
        {
            m_show_viewport = !m_show_viewport;
        }
        if (ImGui::MenuItem("Scene Outliner", nullptr, m_scene_outliner.is_open()))
        {
            m_scene_outliner.toggle_open();
        }
        if (ImGui::MenuItem("Content Browser", nullptr, m_content_browser.is_open()))
        {
            m_content_browser.toggle_open();
        }
        if (ImGui::MenuItem("Output Log", nullptr, DebugLog::s_show))
        {
            DebugLog::s_show = !DebugLog::s_show;
        }
        if (ImGui::MenuItem("Render Debug", nullptr, m_show_render_debug))
        {
            m_show_render_debug = !m_show_render_debug;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("[DEMO] ImPlot", nullptr, m_show_implot_demo))
        {
            m_show_implot_demo = !m_show_implot_demo;
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Overlays"))
    {
        for (auto overlay : engine.get_overlay_manager()->get_overlays())
        {
            bool enabled = overlay->get_visible();
            if (ImGui::MenuItem(overlay->get_name(), nullptr, enabled))
            {
                overlay->set_visible(!enabled);
            }
        }
        ImGui::EndMenu();
    }

    engine.invoke_game_menu_callback(GameEngine::BuildMenuOrder::Last);

    // Centered Play / Pause / Step / Stop controls in menu bar
    build_play_toolbar(engine);

    ImGui::EndMenuBar();
}

void EditorHost::build_play_toolbar(GameEngine& engine)
{
    ImGui::Separator();

    bool const is_edit = (m_play_state == EditorPlayState::Edit);
    bool const is_play = (m_play_state == EditorPlayState::Play);
    bool const is_paused = (m_play_state == EditorPlayState::Paused);

    if (is_play)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.58f, 0.28f, 1.0f));
    }
    if (ImGui::SmallButton(is_paused ? "Resume" : "Play"))
    {
        enter_play_mode(engine);
    }
    if (is_play)
    {
        ImGui::PopStyleColor();
    }

    ImGui::BeginDisabled(is_edit);
    if (is_paused)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.55f, 0.15f, 1.0f));
    }
    if (ImGui::SmallButton("Pause"))
    {
        toggle_pause();
    }
    if (is_paused)
    {
        ImGui::PopStyleColor();
    }
    ImGui::EndDisabled();

    ImGui::BeginDisabled(!is_paused);
    if (ImGui::SmallButton("Step"))
    {
        request_step();
    }
    ImGui::EndDisabled();

    ImGui::BeginDisabled(is_edit);
    if (ImGui::SmallButton("Stop"))
    {
        stop_play_mode(engine);
    }
    ImGui::EndDisabled();

    char const* state_label = is_play ? "[PLAY]" : (is_paused ? "[PAUSED]" : "[EDIT]");
    ImGui::TextDisabled("%s", state_label);

    if (SceneManager* sm = engine.get_scene_manager(); sm)
    {
        ImGui::Separator();
        ImGui::TextDisabled("%s%s", sm->get_scene_name().c_str(), sm->is_dirty() ? "*" : "");
    }
}

void EditorHost::build_viewport(GameEngine& engine, ImGuiID* dock_id)
{
    update_selection_outline(engine);

    if (!m_show_viewport)
    {
        return;
    }

    if (dock_id && (*dock_id != 0))
    {
        ImGui::SetNextWindowDockID(*dock_id, ImGuiCond_Once);
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    bool const vp_open = ImGui::Begin("Viewport##GameViewport", &m_show_viewport);
    ImGui::PopStyleVar();

    if (vp_open)
    {
        ImVec2 const current_size = ImGui::GetContentRegionAvail();
        ImVec2 const screen_pos = ImGui::GetCursorScreenPos();
        ImVec2 const win_pos = ImGui::GetWindowPos();
        ImVec2 const local_origin(screen_pos.x - win_pos.x, screen_pos.y - win_pos.y);

        if (m_last_vp_size.x != current_size.x || m_last_vp_size.y != current_size.y || m_last_vp_pos.x != local_origin.x || m_last_vp_pos.y != local_origin.y)
        {
            m_last_vp_size = current_size;
            m_last_vp_pos = local_origin;
        }

        ImVec2 max_uv{};
        ImTextureID const tex_id = engine.get_viewport_texture_id(max_uv);
        if (tex_id && current_size.x > 0.0f && current_size.y > 0.0f)
        {
            ImGui::Image(tex_id, current_size, ImVec2(0, 0), max_uv);
        }

        bool const image_hovered = ImGui::IsItemHovered();

        if (ImGui::BeginDragDropTarget())
        {
            if (ImGuiPayload const* payload = ImGui::AcceptDragDropPayload(c_content_asset_drag_drop_type); payload && payload->DataSize == sizeof(ContentAssetDragPayload))
            {
                auto const* asset_payload = static_cast<ContentAssetDragPayload const*>(payload->Data);
                if (asset_payload->asset_type == AssetType::Scene)
                {
                    m_content_browser.open_resource_path(asset_payload->resource_path);
                }
                else if (asset_payload->asset_type == AssetType::Model)
                {
                    spawn_model_in_scene(engine, asset_payload->resource_path);
                }
            }
            ImGui::EndDragDropTarget();
        }

        // Overlaid translucent toolbar at top-left of the viewport
        bool const toolbar_hovered = build_viewport_toolbar(engine, screen_pos);
        bool const viewport_interactive = image_hovered && !toolbar_hovered;

        // Gizmo mode hotkeys when viewport is hovered and not typing/moving camera
        if (viewport_interactive && !ImGui::GetIO().WantTextInput && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right))
        {
            if (ImGui::IsKeyPressed(ImGuiKey_W, false))
            {
                m_gizmo.set_mode(TransformGizmo::Mode::Translate);
            }
            else if (ImGui::IsKeyPressed(ImGuiKey_E, false))
            {
                m_gizmo.set_mode(TransformGizmo::Mode::Rotate);
            }
            else if (ImGui::IsKeyPressed(ImGuiKey_R, false))
            {
                m_gizmo.set_mode(TransformGizmo::Mode::Scale);
            }
            else if (ImGui::IsKeyPressed(ImGuiKey_F, false) && m_play_state != EditorPlayState::Play)
            {
                focus_selection(engine);
            }
        }

        engine.update_viewport_layout(
            static_cast<u32>(std::max(0.0f, local_origin.x)),
            static_cast<u32>(std::max(0.0f, local_origin.y)),
            static_cast<u32>(std::max(1.0f, current_size.x)),
            static_cast<u32>(std::max(1.0f, current_size.y)),
            float2(screen_pos.x, screen_pos.y),
            viewport_interactive && !m_gizmo.is_using() && !m_gizmo.is_hovered());

        m_camera.ensure_camera(engine.get_render_world());

        // Transform gizmo overlay for selected entity (in Edit/Paused mode)
        if (m_play_state != EditorPlayState::Play && engine.get_render_world())
        {
            if (m_gizmo.render(
                    m_scene_outliner.get_selected(),
                    engine.get_render_world()->get_view_camera(),
                    screen_pos,
                    current_size,
                    viewport_interactive))
            {
                if (SceneManager* sm = engine.get_scene_manager(); sm)
                {
                    sm->mark_dirty();
                }
            }
        }

        // Click-to-select. Runs after the gizmo so a click on the gizmo never changes the selection.
        update_viewport_pick(engine, screen_pos, viewport_interactive && m_play_state != EditorPlayState::Play);

        if (m_show_viewport_stats)
        {
            build_viewport_stats_hud(engine, screen_pos, current_size);
        }

        engine.get_overlay_manager()->render_viewport();
    }
    ImGui::End();
}

void EditorHost::update_viewport_pick(GameEngine& engine, ImVec2 screen_pos, bool can_pick)
{
    // Guess: 4px matches ImGui's default drag threshold; tune if orbiting still selects things.
    constexpr f32 c_click_max_distance = 4.0f;

    ImGuiIO const& io = ImGui::GetIO();

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        m_pick_press_valid = can_pick && !m_gizmo.is_hovered() && !m_gizmo.is_using();
        m_pick_press_pos = io.MousePos;
    }

    if (m_pick_press_valid && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
    {
        m_pick_press_valid = false;

        f32 const dx = io.MousePos.x - m_pick_press_pos.x;
        f32 const dy = io.MousePos.y - m_pick_press_pos.y;
        bool const is_click = (dx * dx + dy * dy) <= (c_click_max_distance * c_click_max_distance);

        f32 const local_x = m_pick_press_pos.x - screen_pos.x;
        f32 const local_y = m_pick_press_pos.y - screen_pos.y;
        if (is_click && !m_gizmo.is_using() && local_x >= 0.0f && local_y >= 0.0f)
        {
            // The viewport image is shown 1:1 (see get_viewport_texture_id), so ImGui pixels are render target pixels.
            m_pending_pick_request_id = m_next_pick_request_id++;
            if (m_next_pick_request_id == 0)
            {
                m_next_pick_request_id = 1;
            }
            engine.request_viewport_pick(static_cast<u32>(local_x), static_cast<u32>(local_y), m_pending_pick_request_id);
        }
    }

    u32 request_id = 0;
    u32 object_id = 0;
    if (!engine.consume_viewport_pick(request_id, object_id))
    {
        return;
    }

    // Ignore stale results (e.g. a newer click replaced this one).
    if (m_pending_pick_request_id == 0 || request_id != m_pending_pick_request_id)
    {
        return;
    }
    m_pending_pick_request_id = 0;

    // Clicking empty space clears the selection. An id whose entity is gone by now (result is a few frames late)
    // also resolves to an empty handle.
    m_scene_outliner.set_selected(find_entity_by_object_id(engine, object_id));
}

void EditorHost::update_selection_outline(GameEngine& engine) const
{
    u32 object_id = RenderWorldInstance::c_invalid_object_id;

    // Guess: hide the outline in Play mode, like the gizmo.
    Framework::EntityHandle const selected = m_scene_outliner.get_selected();
    if (m_show_viewport && m_play_state != EditorPlayState::Play && selected.is_valid())
    {
        // Outlines the selected entity's own model; children are not included.
        for (Framework::Component* comp : selected->get_components())
        {
            if (!comp || comp->get_type() != Framework::ModelComponent::get_static_type())
            {
                continue;
            }

            auto const* model = static_cast<Framework::ModelComponent const*>(comp);
            if (RenderWorldInstanceRef const& instance = model->get_render_instance(); instance)
            {
                object_id = instance->m_object_id;
                break;
            }
        }
    }

    engine.set_viewport_selected_object_id(object_id);
}

void EditorHost::focus_selection(GameEngine& engine)
{
    Framework::EntityHandle const selected = m_scene_outliner.get_selected();
    if (!selected.is_valid() || !selected->get_parent().is_valid() || !engine.get_render_world())
    {
        return; // Nothing selected, or the implicit Root
    }

    // World-space AABB of every loaded model on the entity and its children.
    hlslpp::float3 bounds_min(std::numeric_limits<f32>::max());
    hlslpp::float3 bounds_max(-std::numeric_limits<f32>::max());
    bool has_bounds = false;

    auto add_entity = [&](auto&& self, Framework::Entity const& ent) -> void
    {
        for (Framework::Component* comp : ent.get_components())
        {
            if (!comp || comp->get_type() != Framework::ModelComponent::get_static_type())
            {
                continue;
            }
            auto const* model_comp = static_cast<Framework::ModelComponent const*>(comp);
            RenderWorldInstanceRef const& instance = model_comp->get_render_instance();
            // Check the model resource itself, not ModelComponent::is_loaded(): that reads the instance's finalised flag, which
            // is only ever set on the graphics thread's copy of the render world, so on this thread it stays false.
            if (!instance || !instance->m_model || !instance->m_model->is_loaded() || !instance->m_model->get())
            {
                continue;
            }

            Math::AABB const box = instance->m_model->get()->get_bounding_box();
            hlslpp::float4x4 const world = ent.get_world_transform();
            for (int corner = 0; corner < 8; ++corner)
            {
                hlslpp::float3 const local(
                    (corner & 1) ? box.max.x : box.min.x,
                    (corner & 2) ? box.max.y : box.min.y,
                    (corner & 4) ? box.max.z : box.min.z);
                hlslpp::float3 const p = hlslpp::mul(hlslpp::float4(local, 1.0f), world).xyz;
                bounds_min = hlslpp::min(bounds_min, p);
                bounds_max = hlslpp::max(bounds_max, p);
                has_bounds = true;
            }
        }

        for (Framework::EntityHandle const& child : ent.get_children())
        {
            if (child.is_valid())
            {
                self(self, *child.get());
            }
        }
    };
    add_entity(add_entity, *selected.get());

    hlslpp::float3 center = selected->get_world_position().xyz;
    f32 radius = 1.0f; // Guess for entities without a model (lights, empty transforms)
    if (has_bounds)
    {
        center = (bounds_min + bounds_max) * 0.5f;
        radius = std::max(0.05f, static_cast<f32>(hlslpp::length(bounds_max - bounds_min)) * 0.5f);
    }

    m_camera.focus(center, radius, engine.get_render_world()->get_view_camera());
}

Framework::EntityHandle EditorHost::find_entity_by_object_id(GameEngine& engine, u32 object_id) const
{
    if (object_id == RenderWorldInstance::c_invalid_object_id)
    {
        return {};
    }

    std::shared_ptr<Framework::World> world = engine.get_world();
    if (!world)
    {
        return {};
    }

    // Linear scan: only runs once per click, so a lookup table is not worth keeping in sync yet.
    // Selects the entity that owns the ModelComponent, i.e. the clicked child rather than its parent.
    for (Framework::Entity* ent : world->get_entities())
    {
        if (!ent)
        {
            continue;
        }

        for (Framework::Component* comp : ent->get_components())
        {
            if (!comp || comp->get_type() != Framework::ModelComponent::get_static_type())
            {
                continue;
            }

            auto const* model = static_cast<Framework::ModelComponent const*>(comp);
            RenderWorldInstanceRef const& instance = model->get_render_instance();
            if (instance && instance->m_object_id == object_id)
            {
                return world->find_by_id(ent->get_id());
            }
        }
    }

    return {};
}

bool EditorHost::build_viewport_toolbar(GameEngine& engine, ImVec2 vp_min)
{
    constexpr f32 c_margin = 10.0f;
    constexpr f32 c_pad_x = 6.0f;
    constexpr f32 c_pad_y = 4.0f;

    ImVec2 const bar_min(vp_min.x + c_margin, vp_min.y + c_margin);
    ImGui::SetCursorScreenPos(ImVec2(bar_min.x + c_pad_x, bar_min.y + c_pad_y));

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);

    ImGui::BeginGroup();

    auto mode_button = [this](char const* label, TransformGizmo::Mode mode, char const* tooltip)
    {
        bool const active = (m_gizmo.get_mode() == mode);
        if (active)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.95f, 0.56f, 0.06f, 0.85f));
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.22f, 0.25f, 0.72f));
        }
        if (ImGui::SmallButton(label))
        {
            m_gizmo.set_mode(mode);
        }
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", tooltip);
        }
    };

    mode_button("Move", TransformGizmo::Mode::Translate, "Translate Gizmo (W)");
    ImGui::SameLine();
    mode_button("Rotate", TransformGizmo::Mode::Rotate, "Rotate Gizmo (E)");
    ImGui::SameLine();
    mode_button("Scale", TransformGizmo::Mode::Scale, "Scale Gizmo (R)");

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    bool const is_local = (m_gizmo.get_space() == TransformGizmo::Space::Local);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.22f, 0.25f, 0.72f));
    if (ImGui::SmallButton(is_local ? "Local" : "World"))
    {
        m_gizmo.set_space(is_local ? TransformGizmo::Space::World : TransformGizmo::Space::Local);
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Toggle World / Local gizmo space");
    }

    ImGui::SameLine();
    bool const snap = m_gizmo.is_snap_enabled();
    ImGui::PushStyleColor(ImGuiCol_Button, snap ? ImVec4(0.25f, 0.55f, 0.85f, 0.85f) : ImVec4(0.22f, 0.22f, 0.25f, 0.72f));
    if (ImGui::SmallButton("Snap"))
    {
        m_gizmo.set_snap_enabled(!snap);
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Toggle transform snapping");
    }

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    bool const is_free = (m_camera.get_mode() == EditorCameraController::Mode::Free);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.22f, 0.25f, 0.72f));
    if (ImGui::SmallButton(is_free ? "Cam: Free" : "Cam: Orbit"))
    {
        m_camera.set_mode(is_free ? EditorCameraController::Mode::Orbit : EditorCameraController::Mode::Free);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Focus"))
    {
        focus_selection(engine);
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Focus the selection (F, or double-click in the Scene Outliner)");
    }
    ImGui::PopStyleColor();

    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, m_show_viewport_stats ? ImVec4(0.25f, 0.55f, 0.85f, 0.85f) : ImVec4(0.22f, 0.22f, 0.25f, 0.72f));
    if (ImGui::SmallButton("Stats"))
    {
        m_show_viewport_stats = !m_show_viewport_stats;
    }
    ImGui::PopStyleColor();

    ImGui::EndGroup();

    ImVec2 const item_min = ImGui::GetItemRectMin();
    ImVec2 const item_max = ImGui::GetItemRectMax();
    ImVec2 const bg_min(item_min.x - c_pad_x, item_min.y - c_pad_y);
    ImVec2 const bg_max(item_max.x + c_pad_x, item_max.y + c_pad_y);

    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(bg_min, bg_max, IM_COL32(12, 12, 16, 150), 5.0f);
    dl->AddRect(bg_min, bg_max, IM_COL32(255, 255, 255, 38), 5.0f, 0, 1.0f);
    dl->ChannelsMerge();

    ImGui::PopStyleVar(3);

    return ImGui::IsMouseHoveringRect(bg_min, bg_max);
}

void EditorHost::build_viewport_stats_hud(GameEngine& engine, ImVec2 vp_min, ImVec2 vp_size)
{
    if (vp_size.x < 180.0f || vp_size.y < 80.0f)
    {
        return;
    }

    MetricsOverlay const* metrics = engine.get_metrics_overlay();
    f64 const frame_ms = metrics ? metrics->get_timer_ms(MetricsOverlay::FrameTime) : 0.0;
    f64 const fps = (frame_ms > 0.001) ? (1000.0 / frame_ms) : static_cast<f64>(ImGui::GetIO().Framerate);
    f64 const render_cpu_ms = metrics ? metrics->get_timer_ms(MetricsOverlay::RenderCPU) : 0.0;
    f64 const render_gpu_ms = metrics ? metrics->get_timer_ms(MetricsOverlay::RenderGPU) : 0.0;

    MemoryTracker const* mem = get_memory_tracker();
    f64 const mem_mb = mem ? (static_cast<f64>(mem->m_total_memory_usage.load()) / (1024.0 * 1024.0)) : 0.0;
    s64 const allocs = mem ? mem->m_current_allocs.load() : 0;

    std::string const line0 = fmt::format("FPS: {:5.1f}  ({:.2f} ms)", fps, frame_ms);
    std::string const line1 = fmt::format("CPU: {:.2f} ms  |  GPU: {:.2f} ms", render_cpu_ms, render_gpu_ms);
    std::string const line2 = fmt::format("Mem: {:.1f} MB  ({} allocs)", mem_mb, allocs);
    std::string const line3 = fmt::format("Viewport: {} x {}", static_cast<u32>(vp_size.x), static_cast<u32>(vp_size.y));

    std::array<std::string const*, 4> const lines = { &line0, &line1, &line2, &line3 };

    f32 max_w = 0.0f;
    f32 const line_h = ImGui::GetTextLineHeightWithSpacing();
    for (std::string const* s : lines)
    {
        ImVec2 const sz = ImGui::CalcTextSize(s->c_str());
        max_w = std::max(max_w, sz.x);
    }

    constexpr f32 c_pad_x = 10.0f;
    constexpr f32 c_pad_y = 7.0f;
    constexpr f32 c_margin = 10.0f;

    f32 const box_w = max_w + c_pad_x * 2.0f;
    f32 const box_h = static_cast<f32>(lines.size()) * line_h + c_pad_y * 2.0f - 2.0f;

    ImVec2 const box_max(vp_min.x + vp_size.x - c_margin, vp_min.y + c_margin + box_h);
    ImVec2 const box_min(box_max.x - box_w, vp_min.y + c_margin);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(vp_min, ImVec2(vp_min.x + vp_size.x, vp_min.y + vp_size.y), true);
    dl->AddRectFilled(box_min, box_max, IM_COL32(12, 12, 16, 140), 5.0f);
    dl->AddRect(box_min, box_max, IM_COL32(255, 255, 255, 38), 5.0f, 0, 1.0f);

    f32 y = box_min.y + c_pad_y;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        ImU32 const text_col = (i == 0) ? IM_COL32(255, 215, 115, 235) : IM_COL32(230, 230, 235, 215);
        dl->AddText(ImVec2(box_min.x + c_pad_x, y), text_col, lines[i]->c_str());
        y += line_h;
    }
    dl->PopClipRect();
}

void EditorHost::build_render_debug_panel(GameEngine& engine, ImGuiID* dock_id)
{
    if (!m_show_render_debug)
    {
        return;
    }

    if (dock_id && (*dock_id != 0))
    {
        ImGui::SetNextWindowDockID(*dock_id, ImGuiCond_Once);
    }

    if (ImGui::Begin("Render Debug", &m_show_render_debug))
    {
        char const* cameras[] = { "Orbit", "Free" };
        s32 cam_mode = static_cast<s32>(m_camera.get_mode());
        if (ImGui::Combo("Editor Camera", &cam_mode, cameras, static_cast<int>(std::size(cameras))))
        {
            m_camera.set_mode(static_cast<EditorCameraController::Mode>(cam_mode));
        }

        char const* debug_modes[] = {
            "Default",
            "(Input) Base Color",
            "(Input) Roughness",
            "(Input) Metalness",
            "(Input) Normals",
            "(Input) AO",
            "(Input) Normals (World)",
            "(Input) Vertex Colours",
            "(Input) UV",
            "Lighting",
            "ForwardPlusDebug"
        };
        extern int g_debug_mode;
        ImGui::Combo("Debug Mode", &g_debug_mode, debug_modes, static_cast<int>(std::size(debug_modes)));
    }
    ImGui::End();
}
