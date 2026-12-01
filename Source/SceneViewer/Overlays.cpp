#include "sceneviewer.pch.h"

#include "core/Math.h"
#include "Overlays.h"
#include <imgui.h>

namespace Framework
{
EntityDebugOverlay::EntityDebugOverlay(Framework::World* world)
  : DebugOverlay(false, "EntityDebugOverlay")
  , m_world(world)
  , m_selected()
{
}

void EntityDebugOverlay::render_tree(Framework::EntityHandle ent)
{
    ImGuiTreeNodeFlags flags = (m_selected == ent ? ImGuiTreeNodeFlags_Selected : 0) | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanFullWidth;

    flags |= ImGuiTreeNodeFlags_DefaultOpen;
    if (ent->m_children.size() == 0)
        flags |= ImGuiTreeNodeFlags_Leaf;

    if (ImGui::TreeNodeEx(ent, flags, ent->get_name()))
    {
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            m_selected = ent;
        }

        for (Framework::EntityHandle child : ent->m_children)
        {
            if (child.is_valid())
                render_tree(child);
        }

        ImGui::TreePop();
    }
    else
    {
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            m_selected = ent;
        }
    }

    if (m_selected && m_selected.get() != m_world->m_root && ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Delete)))
    {
        m_world->remove_entity(m_selected);
    }
}

void EntityDebugOverlay::render_overlay()
{
    if (!m_is_open)
        return;

    if (ImGui::Begin("Scene Outliner", &m_is_open))
    {
        ImGui::Text("Number Of Entities: %zu", m_world->m_entities.size());

        static char s_name_buffer[255]{};
        ImGui::PushID("#EntityName");
        ImGui::InputText("", s_name_buffer, 255, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopID();
        ImGui::SameLine();
        if (ImGui::Button("Create"))
        {
            auto handle = m_world->create_entity();
            handle->set_name(s_name_buffer);

            if (m_selected)
            {
                m_world->attach_to(m_selected, handle);
            }
        }

        render_tree(m_world->m_root);
    }
    ImGui::End();

    bool open = m_selected;
    if (ImGui::Begin("Entity Properties", &open))
    {
        if (m_selected)
        {
            ImGui::Separator();
            Framework::Entity* rot = m_selected;

            ImGui::LabelText("Entity", "%s", rot->get_name());
            ImGui::LabelText("Id", "%llu", m_selected.id);
            ImGui::LabelText("Generation", "%llu", m_selected.generation);
        }
    }
    ImGui::End();
}

void EntityDebugOverlay::render_viewport()
{
#if 0
	static ImGuizmo::OPERATION op = ImGuizmo::OPERATION::TRANSLATE;
	if (GameEngine::instance()->is_key_pressed('W'))
		op = ImGuizmo::OPERATION::TRANSLATE;
	if (GameEngine::instance()->is_key_pressed('E'))
		op = ImGuizmo::OPERATION::ROTATE;
	if (GameEngine::instance()->is_key_pressed('R'))
		op = ImGuizmo::OPERATION::SCALE;

	if (m_selected)
	{
		auto world = GameEngine::instance()->get_render_world();
		auto camera = world->get_view_camera();

		f32 view[16], proj[16];
		hlslpp::store(camera->get_view(), view);
		hlslpp::store(camera->get_proj(), proj);

		f32 matrix[16];
		hlslpp::store(m_selected->get_local_transform(), matrix);

		ImGuizmo::Manipulate(view, proj, op, ImGuizmo::MODE::WORLD, matrix);

		f32 translation[3], scale[3], rotation[3];
		ImGuizmo::DecomposeMatrixToComponents(matrix, translation, rotation, scale);

		float3 t;
		hlslpp::load(t, translation);
		m_selected->set_local_position(t);
	}
#endif
}

} // namespace Framework
