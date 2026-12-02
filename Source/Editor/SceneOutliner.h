#pragma once

#include "Engine/framework/World.h"

class SceneOutliner final
{
public:
    SceneOutliner() = default;
    ~SceneOutliner() = default;

    // Returns true if the scene hierarchy or any inspected property was modified.
    bool render(std::shared_ptr<Framework::World> const& world, ImGuiID* outliner_dock_id = nullptr, ImGuiID* inspector_dock_id = nullptr);

    Framework::EntityHandle get_selected() const { return m_selected; }
    void set_selected(Framework::EntityHandle handle) { m_selected = handle; }

    // True once after the user asked to focus the selection from the outliner (double-click or F). Clears the request.
    bool consume_focus_request()
    {
        bool const requested = m_is_focus_requested;
        m_is_focus_requested = false;
        return requested;
    }

    bool is_open() const { return m_is_open; }
    void set_open(bool open) { m_is_open = open; }
    void toggle_open() { m_is_open = !m_is_open; }

private:
    bool render_entity_tree(Framework::World& world, Framework::EntityHandle handle);
    bool render_inspector(Framework::World& world, ImGuiID* inspector_dock_id);

    Framework::EntityHandle m_selected;
    Framework::EntityHandle m_pending_reparent_child;
    Framework::EntityHandle m_pending_reparent_parent;
    bool m_is_open = true;
    bool m_is_focus_requested = false;
    char m_new_entity_name[128] = "Entity";
    s32 m_selected_component_idx = 0;
};
