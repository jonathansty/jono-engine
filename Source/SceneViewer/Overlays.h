#pragma once

#include "Framework/framework.h"
#include "Debug/OverlayManager.h"

namespace framework
{

class EntityDebugOverlay final : public DebugOverlay
{
public:
    EntityDebugOverlay(framework::World* world);
    ~EntityDebugOverlay() {}

    void render_tree(framework::EntityHandle ent);

#ifdef ENABLE_RTTR
    void render_object(rttr::instance& obj);
#endif

    void RenderOverlay() override;

    void RenderViewport() override;

private:
    framework::EntityHandle m_selected;
    framework::World* m_world;
};

} // namespace framework