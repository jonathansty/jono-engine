#include "editor.pch.h"
#include "DebugLog.h"

#include "core/Logging.h"

bool DebugLog::s_show = true;

void DebugLog::build(ImGuiID* dock_id)
{
    if (dock_id && (*dock_id != 0))
    {
        ImGui::SetNextWindowDockID(*dock_id, ImGuiCond_Once);
    }

    if (ImGui::Begin("Output Log", &s_show, 0))
    {
        static bool s_scroll_to_bottom = true;
        static bool s_shorten_file = true;
        static char s_filter[256] = {};
        ImGui::InputText("Filter", s_filter, 512);
        ImGui::SameLine();
        ImGui::Checkbox("Scroll To Bottom", &s_scroll_to_bottom);
        ImGui::SameLine();
        if (ImGui::Button("Clear"))
        {
            Logger::instance()->clear();
        }

        // ImGui::BeginTable("LogData", 3);
        ImGui::BeginChild("123", ImVec2(0, 0), false, ImGuiWindowFlags_AlwaysHorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        auto const& buffer = Logger::instance()->get_buffer();
        for (auto it = buffer.begin(); it != buffer.end(); ++it)
        {
            LogEntry const* entry = *it;
            if (s_filter[0] != '\0')
            {
                std::string msg = entry->to_message();
                bool passed = (msg.find(s_filter) != std::string::npos);
                if (!passed)
                    continue;
            }

            switch (entry->m_severity)
            {
                case Logger::Severity::Info:
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.3f, 0.3f, 1.0f, 1.0f));
                    break;
                case Logger::Severity::Warning:
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.1f, 1.0f));
                    break;
                case Logger::Severity::Error:
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.1f, 0.1f, 1.0f));
                    break;
                case Logger::Severity::Verbose:
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
                default:
                    break;
            }

            std::string filename = entry->m_file ? entry->m_file : "null";
            if (s_shorten_file && entry->m_file)
            {
                auto path = std::filesystem::path(filename);
                filename = fmt::format("{}", path.filename().string());
            }
            ImGui::Text("[%s(%d)][%s][%s] %s", filename.c_str(), it->m_line, Logging::to_string(it->m_category), Logging::to_string(it->m_severity), it->m_message.c_str());
            ImGui::PopStyleColor();
        }
        if (Logger::instance()->m_has_new_messages && s_scroll_to_bottom)
        {
            Logger::instance()->m_has_new_messages = false;
            ImGui::SetScrollHereY();
        }
        // ImGui::EndTable();
        ImGui::EndChild();
    }
    ImGui::End();
}
