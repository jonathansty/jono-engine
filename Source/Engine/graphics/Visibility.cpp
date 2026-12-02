#include "engine.pch.h"
#include "Visibility.h"
#include "RenderFrame.h"

void VisibilityManager::reset()
{
    m_all_instances.clear();
    for (u32 f = 0; f < *VisibilityFrustum::Count; ++f)
    {
        m_visible_instances[f].clear();
    }
}

void VisibilityManager::add_instance(u32 instance_index)
{
    m_all_instances.push_back(instance_index);
}

void VisibilityManager::run(RenderFrame const& frame, VisibilityParams const& params)
{
    JONO_EVENT();

    for (u32 f = 0; f < *VisibilityFrustum::Count; ++f)
    {
        m_visible_instances[f].reserve(m_all_instances.size());

        for (u32 idx : m_all_instances)
        {
            bool is_visible = true;

            // Do visibility check
            float4x4 const& transform = frame.instances.transforms[idx];
            Math::AABB box = frame.instances.models[idx]->get()->get_bounding_box();

            float3 half_extents = box.size() * 0.5f;
            float3 world_center = hlslpp::mul(float4(box.center(), 1.0f), transform).xyz;
            float3 axis_x = hlslpp::mul(float4(half_extents.x, 0.0f, 0.0f, 0.0f), transform).xyz;
            float3 axis_y = hlslpp::mul(float4(0.0f, half_extents.y, 0.0f, 0.0f), transform).xyz;
            float3 axis_z = hlslpp::mul(float4(0.0f, 0.0f, half_extents.z, 0.0f), transform).xyz;
            f32 world_radius = hlslpp::length(hlslpp::abs(axis_x) + hlslpp::abs(axis_y) + hlslpp::abs(axis_z));

            // Do visibility test against the frustum using a sphere.
            is_visible = Math::test_frustum_sphere(params.frustum[f], world_center, world_radius);

            if (params.force_all_visible)
            {
                is_visible = true;
            }

            if (is_visible)
            {
                m_visible_instances[f].push_back(idx);
            }
        }
    }
}
