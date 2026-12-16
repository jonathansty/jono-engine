#pragma once
#include "OverlayManager.h"

class ImGuiDemoOverlay : public DebugOverlay
{
public:
    ImGuiDemoOverlay()
      : DebugOverlay(false, "ImGuiDemoOverlay")
    {
    }

    void render_overlay() override
    {
        ImGui::ShowDemoWindow(&m_is_open);
    }
};

class ImGuiAboutOverlay : public DebugOverlay
{
public:
    ImGuiAboutOverlay()
      : DebugOverlay(false, "ImGuiAboutOverlay")
    {
    }

    void render_overlay() override
    {
        ImGui::ShowAboutWindow(&m_is_open);
    }
};
