#pragma once

#include "framework/framework.h"
#include "Debug/OverlayManager.h"

namespace Framework
{

class EntityDebugOverlay final : public DebugOverlay
{
public:
    EntityDebugOverlay(Framework::World* world);
    ~EntityDebugOverlay() {}

    void render_tree(Framework::EntityHandle ent);

    void RenderOverlay() override;

    void RenderViewport() override;

private:
    Framework::EntityHandle m_selected;
    Framework::World* m_world;
};

} // namespace Framework