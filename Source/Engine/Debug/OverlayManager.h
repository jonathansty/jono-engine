#pragma once
#include "singleton.h"

// #TODO: Make common render context interface to avoid having to do this
struct Dx11RenderContext;
using RenderContext = Dx11RenderContext;

struct ENGINE_API IOverlay
{
    virtual ~IOverlay() = default;

    // Render function called when building ImGui UI
    virtual void render_overlay() = 0;

    // Render function called when rendering the ImGui viewport
    virtual void render_viewport() {}

    virtual void render_3d(RenderContext& ctx) {}
};

class ENGINE_API DebugOverlay : public IOverlay
{
public:
    DebugOverlay(bool is_open, std::string name);
    ~DebugOverlay() override = default;

    char const* get_name() const;

    bool get_visible() const { return m_is_open; }
    void set_visible(bool visible);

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

    void render_overlay() override;
    void render_viewport() override;
    void render_3d(RenderContext& ctx) override;

    void register_overlay(DebugOverlay* overlay);
    void unregister_overlay(DebugOverlay* overlay);

    DebugOverlay* get_overlay(std::string const& name);

    std::vector<DebugOverlay*> get_overlays() const;

private:
    std::unordered_map<std::string, DebugOverlay*> m_overlays;
};
