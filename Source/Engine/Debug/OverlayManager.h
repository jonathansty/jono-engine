#pragma once
#include "singleton.h"

// #TODO: Make common render context interface to avoid having to do this
struct Dx11RenderContext;
using RenderContext = Dx11RenderContext;

struct ENGINE_API IOverlay
{
    virtual ~IOverlay() = default;

    // Render function called when building ImGui UI
    virtual void RenderOverlay() = 0;

    // Render function called when rendering the ImGui viewport
    virtual void RenderViewport() {}

    virtual void Render3D(RenderContext& ctx) {}
};

class ENGINE_API DebugOverlay : public IOverlay
{
public:
    DebugOverlay(bool is_open, std::string name);
    ~DebugOverlay() override = default;

    char const* GetName() const;

    bool GetVisible() const { return m_is_open; }
    void SetVisible(bool visible);

protected:
    bool m_is_open = false;
    std::string m_name;

private:
    friend class OverlayManager;
};

class OverlayManager : public DebugOverlay
{
public:
    OverlayManager(bool is_open = false)
      : DebugOverlay(is_open, "Overlays") {}
    ~OverlayManager() override;

    void RenderOverlay() override;
    void RenderViewport() override;
    void Render3D(RenderContext& ctx) override;

    void register_overlay(DebugOverlay* overlay);
    void unregister_overlay(DebugOverlay* overlay);

    DebugOverlay* get_overlay(std::string const& name);

    std::vector<DebugOverlay*> get_overlays() const;

private:
    std::unordered_map<std::string, DebugOverlay*> m_overlays;
};
