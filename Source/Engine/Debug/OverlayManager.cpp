#include "engine.pch.h"
#include "OverlayManager.h"
#include <algorithm>
#include <imgui.h>

void OverlayManager::register_overlay(DebugOverlay* overlay)
{
    assert(m_overlays.find(overlay->get_name()) == m_overlays.end());
    m_overlays[overlay->get_name()] = overlay;
}

void OverlayManager::unregister_overlay(DebugOverlay* overlay)
{
    assert(m_overlays.find(overlay->get_name()) != m_overlays.end());
    m_overlays.erase(overlay->get_name());
}

DebugOverlay* OverlayManager::get_overlay(std::string const& name)
{
    return m_overlays[name];
}

std::vector<DebugOverlay*> OverlayManager::get_overlays() const
{
    std::vector<DebugOverlay*> overlays;
    std::transform(m_overlays.begin(), m_overlays.end(), std::back_inserter(overlays), [](std::pair<std::string, DebugOverlay*> const& element)
        { return element.second; });
    return overlays;
}

OverlayManager::~OverlayManager()
{
    for (auto& overlay : m_overlays)
    {
        delete overlay.second;
    }
    m_overlays.clear();
}

void OverlayManager::render_overlay()
{
    if (m_is_open)
    {
        if (ImGui::Begin(m_name.c_str(), &m_is_open))
        {
            for (auto& overlay : m_overlays)
            {
                ImGui::PushID(overlay.second);
                ImGui::Checkbox("", &overlay.second->m_is_open);
                ImGui::SameLine();
                char const* const d = overlay.second->get_name();
                ImGui::Text(d);
                ImGui::PopID();
            }
            //
        }
        ImGui::End();
    }

    for (auto& overlay : m_overlays)
    {
        if (overlay.second->m_is_open)
        {
            overlay.second->render_overlay();
        }
    }
}

void OverlayManager::render_viewport()
{
    for (auto& overlay : m_overlays)
    {
        if (overlay.second->m_is_open)
        {
            overlay.second->render_viewport();
        }
    }
}

void OverlayManager::render_3d(Graphics::RenderContext& ctx)
{
    for (auto& overlay : m_overlays)
    {
        if (overlay.second->m_is_open)
        {
            overlay.second->render_3d(ctx);
        }
    }
}

DebugOverlay::DebugOverlay(bool is_open, std::string name)
  : m_is_open(is_open)
  , m_name(std::move(name))
{
}

char const* DebugOverlay::get_name() const
{
    return m_name.c_str();
}

void DebugOverlay::set_visible(bool visible)
{
    if (!m_is_open)
    {
        ImGui::SetWindowFocus("Overlays");
    }
    m_is_open = visible;
}
