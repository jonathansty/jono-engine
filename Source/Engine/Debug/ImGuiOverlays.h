#pragma once
#include "OverlayManager.h"

class ImGuiDemoOverlay : public DebugOverlay
{
public:
    ImGuiDemoOverlay()
      : DebugOverlay(false, "ImGuiDemoOverlay")
    {
    }

    void RenderOverlay() override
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

    void RenderOverlay() override
    {
        ImGui::ShowAboutWindow(&m_is_open);
    }
};
