#include "editor.pch.h"
#include "SceneOutliner.h"

#include "TypeInspector.h"
#include "Engine/core/Math.h"
#include "Engine/framework/Component.h"
#include "Engine/framework/Entity.h"

#include <algorithm>
#include <cstring>

namespace
{

constexpr char const* c_outliner_entity_drag_type = "SCENE_OUTLINER_ENTITY";

struct OutlinerEntityDragPayload
{
    Framework::EntityHandle handle;
};

} // namespace

bool SceneOutliner::render(std::shared_ptr<Framework::World> const& world, ImGuiID* outliner_dock_id, ImGuiID* inspector_dock_id)
{
    if (!m_is_open || !world)
    {
        return false;
    }

    bool modified = false;
    m_pending_reparent_child.clear();
    m_pending_reparent_parent.clear();

    if (outliner_dock_id && (*outliner_dock_id != 0))
    {
        ImGui::SetNextWindowDockID(*outliner_dock_id, ImGuiCond_Once);
    }

    if (ImGui::Begin("Scene Outliner", &m_is_open))
    {
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false) && m_selected.is_valid())
        {
            m_is_focus_requested = true;
        }

        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 70.0f);
        ImGui::InputText("##NewEntityName", m_new_entity_name, sizeof(m_new_entity_name));
        ImGui::SameLine();
        if (ImGui::Button("Create", ImVec2(62.0f, 0.0f)))
        {
            Framework::EntityHandle handle = world->create_entity();
            handle->set_name(m_new_entity_name[0] != '\0' ? m_new_entity_name : "Entity");
            Framework::EntityHandle parent = m_selected.is_valid() ? m_selected : world->get_root();
            world->attach_to(parent, handle);
            m_selected = handle;
            modified = true;
        }

        ImGui::Separator();

        Framework::EntityHandle root = world->get_root();
        if (root.is_valid())
        {
            modified |= render_entity_tree(*world, root);
        }

        // Apply deferred drag-drop reparenting after tree traversal completes
        if (m_pending_reparent_child.is_valid() && m_pending_reparent_parent.is_valid())
        {
            if (world->attach_to(m_pending_reparent_parent, m_pending_reparent_child))
            {
                modified = true;
            }
        }

        if (m_selected.is_valid() && m_selected != root && ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        {
            if (world->remove_entity(m_selected))
            {
                modified = true;
            }
            m_selected.clear();
        }
    }
    ImGui::End();

    modified |= render_inspector(*world, inspector_dock_id);
    return modified;
}

bool SceneOutliner::render_entity_tree(Framework::World& world, Framework::EntityHandle handle)
{
    if (!handle.is_valid())
    {
        return false;
    }

    bool modified = false;
    Framework::Entity* ent = handle.get();
    ImGui::PushID(static_cast<int>(handle.id));

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen;
    if (m_selected == handle)
    {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    if (ent->get_children().empty())
    {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }

    char const* label = (ent->get_name() && ent->get_name()[0] != '\0') ? ent->get_name() : "<Unnamed>";
    bool const open = ImGui::TreeNodeEx(label, flags);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        m_selected = handle;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && handle != world.get_root())
    {
        m_selected = handle;
        m_is_focus_requested = true;
    }

    // Drag source for non-root entities
    if (handle != world.get_root() && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
    {
        OutlinerEntityDragPayload payload{ handle };
        ImGui::SetDragDropPayload(c_outliner_entity_drag_type, &payload, sizeof(payload));
        ImGui::TextUnformatted(label);
        ImGui::EndDragDropSource();
    }

    // Drop target on any entity (including Root) to reparent
    if (ImGui::BeginDragDropTarget())
    {
        if (ImGuiPayload const* payload = ImGui::AcceptDragDropPayload(c_outliner_entity_drag_type);
            payload && payload->DataSize == sizeof(OutlinerEntityDragPayload))
        {
            auto const* dragged = static_cast<OutlinerEntityDragPayload const*>(payload->Data);
            if (dragged->handle.is_valid() && dragged->handle != handle)
            {
                m_pending_reparent_child = dragged->handle;
                m_pending_reparent_parent = handle;
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextItem("##EntityCtx"))
    {
        if (ImGui::MenuItem("Add Child Entity"))
        {
            Framework::EntityHandle child = world.create_entity();
            child->set_name("Entity");
            world.attach_to(handle, child);
            m_selected = child;
            modified = true;
        }
        if (handle != world.get_root() && ImGui::MenuItem("Delete"))
        {
            if (world.remove_entity(handle))
            {
                modified = true;
            }
            if (m_selected == handle)
            {
                m_selected.clear();
            }
        }
        ImGui::EndPopup();
    }

    if (open)
    {
        // Copy children list because context-menu Delete may mutate it
        std::vector<Framework::EntityHandle> const children = ent->get_children();
        for (Framework::EntityHandle child : children)
        {
            modified |= render_entity_tree(world, child);
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
    return modified;
}

bool SceneOutliner::render_inspector(Framework::World& world, ImGuiID* inspector_dock_id)
{
    bool modified = false;

    if (inspector_dock_id && (*inspector_dock_id != 0))
    {
        ImGui::SetNextWindowDockID(*inspector_dock_id, ImGuiCond_Once);
    }

    if (ImGui::Begin("Inspector"))
    {
        if (!m_selected.is_valid())
        {
            ImGui::TextDisabled("Select an entity in the Scene Outliner.");
        }
        else
        {
            Framework::Entity* ent = m_selected.get();

            char name_buf[256]{};
            char const* current_name = ent->get_name() ? ent->get_name() : "";
            std::size_t const len = std::min(std::strlen(current_name), sizeof(name_buf) - 1);
            if (len > 0)
            {
                std::memcpy(name_buf, current_name, len);
            }
            if (ImGui::InputText("Name", name_buf, sizeof(name_buf)))
            {
                ent->set_name(name_buf);
                modified = true;
            }
            ImGui::TextDisabled("ID: 0x%016llx", ent->get_id().get_hash());
            ImGui::Separator();

            // Transform section
            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
            {
                f32 pos[4]{};
                hlslpp::store(ent->get_local_position(), pos);
                if (ImGui::DragFloat3("Position", pos, 0.1f))
                {
                    ent->set_local_position(hlslpp::float3(pos[0], pos[1], pos[2]));
                    modified = true;
                }

                hlslpp::float3 euler = hlslpp::degrees(hlslpp_helpers::to_euler(ent->get_rotation()));
                f32 rot[4]{};
                hlslpp::store(euler, rot);
                if (ImGui::DragFloat3("Rotation", rot, 0.5f))
                {
                    ent->set_rotation(hlslpp::quaternion::rotation_euler_zxy(hlslpp::radians(hlslpp::float3(rot[0], rot[1], rot[2]))));
                    modified = true;
                }

                f32 scale[4]{};
                hlslpp::store(ent->get_local_scale(), scale);
                if (ImGui::DragFloat3("Scale", scale, 0.05f))
                {
                    ent->set_local_scale(hlslpp::float3(scale[0], scale[1], scale[2]));
                    modified = true;
                }
            }

            // Add Component selector (powered by TypeManager)
            ImGui::Separator();
            std::vector<TypeMetaData const*> comp_types = TypeManager::instance()->get_derived_types(Framework::Component::get_static_type());
            if (!comp_types.empty())
            {
                m_selected_component_idx = std::clamp(m_selected_component_idx, 0, static_cast<s32>(comp_types.size()) - 1);
                char const* preview = comp_types[static_cast<std::size_t>(m_selected_component_idx)]->m_name;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 50.0f);
                if (ImGui::BeginCombo("##AddCompCombo", preview))
                {
                    for (std::size_t i = 0; i < comp_types.size(); ++i)
                    {
                        bool const selected = (static_cast<s32>(i) == m_selected_component_idx);
                        if (ImGui::Selectable(comp_types[i]->m_name, selected))
                        {
                            m_selected_component_idx = static_cast<s32>(i);
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                if (ImGui::Button("Add"))
                {
                    TypeMetaData const* meta = comp_types[static_cast<std::size_t>(m_selected_component_idx)];
                    if (Framework::Component* comp = TypeManager::instance()->create_object<Framework::Component>(meta); comp)
                    {
                        world.attach_to(m_selected, comp);
                        modified = true;
                    }
                }
            }

            // Reflected component properties
            for (Framework::Component* comp : ent->get_components())
            {
                if (!comp)
                {
                    continue;
                }
                TypeMetaData const* meta = comp->get_type();
                char const* comp_name = (meta && meta->m_name) ? meta->m_name : "Component";

                ImGui::PushID(comp);
                if (ImGui::CollapsingHeader(comp_name, ImGuiTreeNodeFlags_DefaultOpen))
                {
                    if (meta)
                    {
                        modified |= TypeInspector::render_object(comp, meta);
                    }
                }
                ImGui::PopID();
            }
        }
    }
    ImGui::End();

    return modified;
}
