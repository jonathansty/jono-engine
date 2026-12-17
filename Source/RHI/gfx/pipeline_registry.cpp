#include "rhi.pch.h"
#include "pipeline_registry.h"
#include "rhi_core/core_log.h"

namespace gfx
{

PipelineRegistry& PipelineRegistry::get()
{
    static PipelineRegistry s_instance;
    return s_instance;
}

void PipelineRegistry::init()
{
}

void PipelineRegistry::deinit()
{
    // Every pipeline should have been destroyed (and so unregistered) by now.
    if (!m_entries.empty())
    {
        Log::warning(LogCategory::RHI, "[PipelineRegistry] {} pipelines still registered at shutdown", m_entries.size());
    }
    m_entries.clear();
}

void PipelineRegistry::register_pipeline(PipelineHandle const& pipeline, PipelineDesc const& desc)
{
    m_entries.push_back({ pipeline, desc });
}

void PipelineRegistry::unregister_pipeline(PipelineHandle const& pipeline)
{
    std::erase_if(m_entries, [&pipeline](Entry const& entry) { return entry.pipeline == pipeline; });
}

bool PipelineRegistry::uses_any(PipelineDesc const& desc, std::span<const ShaderHandle> shaders)
{
    // Unused stages hold invalid handles, which never match a changed shader.
    return std::ranges::any_of(shaders, [&desc](ShaderHandle shader)
    {
        return shader == desc.vs_shader || shader == desc.ps_shader || shader == desc.cs_shader;
    });
}

bool PipelineRegistry::rebuild_all()
{
    RHI::get()->wait_idle();

    bool all_success = true;
    for (Entry const& entry : m_entries)
    {
        // Rebuild first, so one failure doesn't skip the rest.
        all_success = RHI::get()->recreate_pipeline(entry.pipeline, entry.desc) && all_success;
    }
    return all_success;
}

bool PipelineRegistry::rebuild(std::span<const ShaderHandle> changed_shaders)
{
    RHI::get()->wait_idle();

    // Each entry is checked once, so a pipeline using several changed shaders is rebuilt once.
    bool all_success = true;
    for (Entry const& entry : m_entries)
    {
        if (uses_any(entry.desc, changed_shaders))
        {
            all_success = RHI::get()->recreate_pipeline(entry.pipeline, entry.desc) && all_success;
        }
    }
    return all_success;
}

} // namespace gfx
