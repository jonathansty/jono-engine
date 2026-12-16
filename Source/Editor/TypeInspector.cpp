#include "editor.pch.h"
#include "TypeInspector.h"

#include "core/Math.h"

#include <algorithm>
#include <cstring>

namespace TypeInspector
{

bool render_object(void* instance, TypeMetaData const* type)
{
    if (!instance || !type)
    {
        return false;
    }

    bool modified = false;
    ImGui::PushID(instance);

    type->for_each_field(
        [instance, &modified](FieldMetaData const& field)
        {
            void* ptr = field.get_ptr(instance);
            ImGui::PushID(field.name);
            ImGui::BeginDisabled(field.read_only);

            switch (field.type)
            {
                case FieldType::Bool:
                    modified |= ImGui::Checkbox(field.name, static_cast<bool*>(ptr));
                    break;
                case FieldType::S32:
                    modified |= ImGui::InputInt(field.name, static_cast<s32*>(ptr));
                    break;
                case FieldType::U32:
                    modified |= ImGui::InputScalar(field.name, ImGuiDataType_U32, ptr);
                    break;
                case FieldType::S64:
                    modified |= ImGui::InputScalar(field.name, ImGuiDataType_S64, ptr);
                    break;
                case FieldType::U64:
                    modified |= ImGui::InputScalar(field.name, ImGuiDataType_U64, ptr);
                    break;
                case FieldType::F32:
                    modified |= ImGui::DragFloat(field.name, static_cast<f32*>(ptr), 0.05f);
                    break;
                case FieldType::F64:
                    modified |= ImGui::InputDouble(field.name, static_cast<f64*>(ptr), 0.01, 0.1);
                    break;
                case FieldType::String:
                {
                    auto* str = static_cast<std::string*>(ptr);
                    char buf[512]{};
                    std::size_t const len = std::min(str->size(), sizeof(buf) - 1);
                    if (len > 0)
                    {
                        std::memcpy(buf, str->data(), len);
                    }
                    if (ImGui::InputText(field.name, buf, sizeof(buf), ImGuiInputTextFlags_EnterReturnsTrue))
                    {
                        *str = buf;
                        modified = true;
                    }
                    break;
                }
                case FieldType::Float2:
                {
                    f32 v[2]{};
                    hlslpp::store(*static_cast<hlslpp::float2*>(ptr), v);
                    if (ImGui::DragFloat2(field.name, v, 0.05f))
                    {
                        hlslpp::load(*static_cast<hlslpp::float2*>(ptr), v);
                        modified = true;
                    }
                    break;
                }
                case FieldType::Float3:
                {
                    f32 v[3]{};
                    hlslpp::store(*static_cast<hlslpp::float3*>(ptr), v);
                    if (ImGui::DragFloat3(field.name, v, 0.05f))
                    {
                        hlslpp::load(*static_cast<hlslpp::float3*>(ptr), v);
                        modified = true;
                    }
                    break;
                }
                case FieldType::Float4:
                {
                    f32 v[4]{};
                    hlslpp::store(*static_cast<hlslpp::float4*>(ptr), v);
                    if (ImGui::DragFloat4(field.name, v, 0.05f))
                    {
                        hlslpp::load(*static_cast<hlslpp::float4*>(ptr), v);
                        modified = true;
                    }
                    break;
                }
                case FieldType::Enum:
                {
                    if (field.size == sizeof(u32))
                    {
                        modified |= ImGui::InputScalar(field.name, ImGuiDataType_U32, ptr);
                    }
                    break;
                }
                case FieldType::Struct:
                {
                    if (TypeMetaData const* st = field.get_struct_type(); st && ImGui::TreeNodeEx(field.name, ImGuiTreeNodeFlags_DefaultOpen))
                    {
                        modified |= render_object(ptr, st);
                        ImGui::TreePop();
                    }
                    break;
                }
                default:
                    ImGui::LabelText(field.name, "(%s)", field_type_to_string(field.type));
                    break;
            }

            ImGui::EndDisabled();
            ImGui::PopID();
        },
        true);

    ImGui::PopID();
    return modified;
}

} // namespace TypeInspector

void TypeRegistryOverlay::render_overlay()
{
    if (!m_is_open)
    {
        return;
    }

    if (ImGui::Begin("Type Registry", &m_is_open))
    {
        TypeManager const* mgr = TypeManager::instance();
        std::vector<TypeMetaData const*> types = mgr->get_all_types();
        std::sort(types.begin(), types.end(),
            [](TypeMetaData const* a, TypeMetaData const* b)
            {
                return std::string_view(a->m_path ? a->m_path : "") < std::string_view(b->m_path ? b->m_path : "");
            });

        ImGui::Text("Registered Types: %zu", types.size());
        ImGui::Separator();

        ImGuiTableFlags const flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
        if (ImGui::BeginTable("##TypeRegistryTable", 5, flags))
        {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.25f);
            ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthStretch, 0.35f);
            ImGui::TableSetupColumn("Base", ImGuiTableColumnFlags_WidthFixed, 120.0f);
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 60.0f);
            ImGui::TableSetupColumn("Fields", ImGuiTableColumnFlags_WidthFixed, 60.0f);
            ImGui::TableHeadersRow();

            for (TypeMetaData const* meta : types)
            {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (!meta->m_fields.empty())
                {
                    if (ImGui::TreeNode(meta->m_name ? meta->m_name : "<unnamed>"))
                    {
                        for (FieldMetaData const& f : meta->m_fields)
                        {
                            ImGui::BulletText("%s (%s, +%zu, %zuB)", f.name, field_type_to_string(f.type), f.offset, f.size);
                        }
                        ImGui::TreePop();
                    }
                }
                else
                {
                    ImGui::TextUnformatted(meta->m_name ? meta->m_name : "<unnamed>");
                }

                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%s", meta->m_path ? meta->m_path : "");

                ImGui::TableSetColumnIndex(2);
                TypeMetaData const* base_type = meta->get_base_type();
                ImGui::TextDisabled("%s", (base_type && base_type->m_name) ? base_type->m_name : "-");

                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%zu", meta->m_size);

                ImGui::TableSetColumnIndex(4);
                ImGui::Text("%zu", meta->m_fields.size());
            }

            ImGui::EndTable();
        }
    }
    ImGui::End();
}
