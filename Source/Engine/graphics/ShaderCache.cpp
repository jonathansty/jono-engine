#include "engine.pch.h"
#include "ShaderCache.h"

#include "core/Logging.h"

namespace Graphics
{

std::shared_ptr<Shader> ShaderCache::find_or_create(ShaderCreateParams const& params)
{
    if (auto it = m_shaders.find(params); it != m_shaders.end())
    {
        return it->second;
    }

    // Shader doesn't exist? Then compile it.
    std::shared_ptr<Shader> result = nullptr;

    std::vector<u8> bytecode;
    if (ShaderCompiler::compile(params.path.c_str(), params.params, bytecode))
    {
        result = Shader::create(params.params.stage, bytecode.data(), static_cast<u32>(bytecode.size()), params.path.c_str());
    }
    else
    {
        return nullptr;
    }

    // Always populate the cache and return a shader object so we can check if the shader is valid when trying to bind it to allow hot reloading.
    m_shaders[params] = result;
    return m_shaders[params];
}

bool ShaderCache::reload_all()
{
    bool success = true;
    for (auto it : m_shaders)
    {
        std::vector<u8> bytecode;
        if (!ShaderCompiler::compile(it.first.path.c_str(), it.first.params, bytecode))
        {
            success = false;

            // Set invalid shader
            // auto tmp = std::make_shared<Shader>();
            //*it.second = *tmp;
        }
        else
        {
            it.second = nullptr;
            it.second = std::move(Shader::create(it.first.params.stage, bytecode.data(), static_cast<u32>(bytecode.size())));
        }
    }
    return success;
}

bool ShaderCache::reload(ShaderCreateParams const& params)
{
    auto it = m_shaders.find(params);
    if (it == m_shaders.end())
    {
        LOG_ERROR(Graphics, "Failed to find compiled shader \"{}\"", params.path.c_str());
        return false;
    }
    std::vector<u8> bytecode;
    if (!ShaderCompiler::compile(it->first.path.c_str(), it->first.params, bytecode))
    {
        // Set invalid shader
        auto tmp = std::make_shared<Shader>();
        *it->second = *tmp;

        return false;
    }

    auto tmp = Shader::create(it->first.params.stage, bytecode.data(), static_cast<u32>(bytecode.size()));
    *it->second = *tmp;
    return true;
}

void ShaderCache::clear()
{
    m_shaders.clear();
}

} // namespace Graphics