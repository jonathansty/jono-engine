#pragma once
#include "core/Math.h"

class RenderWorldInstance;

enum class VisibilityFrustum : u32
{
    Main,
    CSM0,
    CSM1,
    CSM2,
    CSM3,
    Count
};
ENUM_UNDERLYING_TYPE(VisibilityFrustum);

struct VisibilityParams
{
    std::array<Math::Frustum, *VisibilityFrustum::Count> frustum;
};

class VisibilityManager final
{
public:
    VisibilityManager() = default;
    ~VisibilityManager() = default;

    VisibilityManager(VisibilityManager const&) = delete;
    VisibilityManager& operator=(VisibilityManager const&) = delete;

    void reset();
    void add_instance(RenderWorldInstance* inst);
    void run(VisibilityParams const& params);

    std::vector<RenderWorldInstance*> const& get_visible_instances(VisibilityFrustum frustum = VisibilityFrustum::Main) const { return m_visible_instances[*frustum]; }

private:
    // All instances in the world
    std::vector<RenderWorldInstance*> m_all_instances;

    // Visible instances in the main opaque pass
    std::array<std::vector<RenderWorldInstance*>, *VisibilityFrustum::Count> m_visible_instances;
};