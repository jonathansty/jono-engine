#pragma once
#include "core/Math.h"

struct RenderFrame;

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
    bool force_all_visible = false;
};

// Frustum culling over the instances of a RenderFrame. Instances are referred to by their index in RenderFrame::instances.
class VisibilityManager final
{
public:
    VisibilityManager() = default;
    ~VisibilityManager() = default;

    VisibilityManager(VisibilityManager const&) = delete;
    VisibilityManager& operator=(VisibilityManager const&) = delete;

    void reset();
    void add_instance(u32 instance_index);
    void run(RenderFrame const& frame, VisibilityParams const& params);

    std::vector<u32> const& get_visible_instances(VisibilityFrustum frustum = VisibilityFrustum::Main) const { return m_visible_instances[*frustum]; }

private:
    // Candidate instances (ready to render)
    std::vector<u32> m_all_instances;

    // Visible instances per frustum
    std::array<std::vector<u32>, *VisibilityFrustum::Count> m_visible_instances;
};
