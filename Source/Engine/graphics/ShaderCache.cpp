#include "engine.pch.h"
#include "ShaderCache.h"

#include "core/Logging.h"
#include "gfx/pipeline_registry.h"

#include <algorithm>

namespace Graphics
{

std::shared_ptr<Shader> ShaderCache::find_or_create(ShaderCreateParams const& params)
{
    // Held across the compile on purpose: two loader threads asking for the same shader compile it once.
    std::scoped_lock lock(m_mutex);

    if (auto it = m_shaders.find(params); it != m_shaders.end())
    {
        return it->second->is_valid() ? it->second : nullptr;
    }

    gfx::ShaderHandle handle = ShaderCompiler::compile(params.path.c_str(), params.params);
    std::shared_ptr<Shader> result = Shader::create(params.params.stage, handle, params.path.c_str());

    // Always populate the cache, even on failure, so a hot reload can make the shader valid later.
    m_shaders[params] = result;

    if (!result->is_valid())
    {
        LOG_ERROR(Graphics, "Failed to compile shader \"{}\"", params.path);
        return nullptr;
    }
    return result;
}

size_t ShaderCache::reload_changed()
{
    std::scoped_lock lock(m_mutex);

    std::vector<gfx::ShaderHandle> changed = gfx::ShaderCache::get().reload_changed();
    if (changed.empty())
    {
        LOG_INFO(Graphics, "Shader reload: no shaders changed");
        return 0;
    }

    for (auto& [params, shader] : m_shaders)
    {
        if (std::ranges::find(changed, shader->get_handle()) != changed.end())
        {
            shader->refresh();
        }
    }

    bool const rebuilt = gfx::PipelineRegistry::get().rebuild(changed);
    if (!rebuilt)
    {
        LOG_ERROR(Graphics, "Shader reload: failed to rebuild one or more pipelines");
    }
    LOG_INFO(Graphics, "Shader reload: reloaded {} shader(s)", changed.size());
    return changed.size();
}

bool ShaderCache::reload_all()
{
    std::scoped_lock lock(m_mutex);

    bool const success = gfx::ShaderCache::get().reload_all();
    for (auto& [params, shader] : m_shaders)
    {
        shader->refresh();
    }
    if (!success)
    {
        return false;
    }
    return gfx::PipelineRegistry::get().rebuild_all();
}

bool ShaderCache::reload(ShaderCreateParams const& params)
{
    std::scoped_lock lock(m_mutex);

    if (m_shaders.find(params) == m_shaders.end())
    {
        LOG_ERROR(Graphics, "Failed to find compiled shader \"{}\"", params.path.c_str());
        return false;
    }

    bool const success = gfx::ShaderCache::get().reload_all();
    for (auto& [key, shader] : m_shaders)
    {
        shader->refresh();
    }
    if (!success)
    {
        return false;
    }
    return gfx::PipelineRegistry::get().rebuild_all();
}

void ShaderCache::clear()
{
    std::scoped_lock lock(m_mutex);
    m_shaders.clear();
}

std::vector<std::pair<ShaderCreateParams, std::shared_ptr<Shader>>> ShaderCache::snapshot() const
{
    std::scoped_lock lock(m_mutex);
    return { m_shaders.begin(), m_shaders.end() };
}

} // namespace Graphics
