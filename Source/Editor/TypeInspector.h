#pragma once

#include "Debug/OverlayManager.h"
#include "core/Types/TypeManager.h"

namespace TypeInspector
{

// Renders editable ImGui widgets for all reflected fields of an object (including base classes).
// Returns true if any field value was modified.
ENGINE_API bool render_object(void* instance, TypeMetaData const* type);

} // namespace TypeInspector

class ENGINE_API TypeRegistryOverlay final : public DebugOverlay
{
public:
    TypeRegistryOverlay()
      : DebugOverlay(false, "TypeRegistryOverlay")
    {
    }
    ~TypeRegistryOverlay() override = default;

    void render_overlay() override;
};
