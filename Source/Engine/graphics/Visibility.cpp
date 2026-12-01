#include "engine.pch.h"
#include "Visibility.h"
#include "RenderWorld.h"
#include "RendererDebug.h"

void VisibilityManager::reset()
{
    m_all_instances.clear();
    for (u32 f = 0; f < *VisibilityFrustum::Count; ++f)
    {
        m_visible_instances[f].clear();
    }
}

void VisibilityManager::add_instance(RenderWorldInstance* inst)
{
    m_all_instances.push_back(inst);
}

void VisibilityManager::run(VisibilityParams const& params)
{
    JONO_EVENT();

    for (u32 f = 0; f < *VisibilityFrustum::Count; ++f)
    {
        m_visible_instances[f].reserve(m_all_instances.size());

        for (RenderWorldInstance* inst : m_all_instances)
        {
            bool is_visible = true;

            // Do visibility check
            Math::AABB box = inst->m_model->get()->get_bounding_box();

            float3 half_extents = box.size() * 0.5f;
            float3 world_center = hlslpp::mul(float4(box.center(), 1.0f), inst->m_transform).xyz;
            float3 axis_x = hlslpp::mul(float4(half_extents.x, 0.0f, 0.0f, 0.0f), inst->m_transform).xyz;
            float3 axis_y = hlslpp::mul(float4(0.0f, half_extents.y, 0.0f, 0.0f), inst->m_transform).xyz;
            float3 axis_z = hlslpp::mul(float4(0.0f, 0.0f, half_extents.z, 0.0f), inst->m_transform).xyz;
            f32 world_radius = hlslpp::length(hlslpp::abs(axis_x) + hlslpp::abs(axis_y) + hlslpp::abs(axis_z));

            // Do visibility test against the frustum using a sphere.
            is_visible = Math::test_frustum_sphere(params.frustum[f], world_center, world_radius);

            if (Graphics::RendererDebugTool::s_force_all_visible)
            {
                is_visible = true;
            }

            if (is_visible)
            {
                m_visible_instances[f].push_back(inst);
            }
        }
    }
}
