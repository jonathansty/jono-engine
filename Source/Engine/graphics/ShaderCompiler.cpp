#include "engine.pch.h"
#include "ShaderCompiler.h"

#include "core/Logging.h"

namespace ShaderCompiler
{

SlangStage to_slang_stage(ShaderStage stage)
{
    switch (stage)
    {
        case ShaderStage::Vertex:
            return SLANG_STAGE_VERTEX;
        case ShaderStage::Pixel:
            return SLANG_STAGE_FRAGMENT;
        case ShaderStage::Compute:
            return SLANG_STAGE_COMPUTE;
        default:
            return SLANG_STAGE_NONE;
    }
}

gfx::ShaderHandle compile(char const* shader, CompileParameters const& parameters)
{
    if (!shader || !*shader)
    {
        LOG_ERROR(Graphics, "Shader compile requested with an empty path");
        return {};
    }

    LOG_VERBOSE(Graphics, "[SHDRCMP] {}", shader);

    std::vector<gfx::ShaderDefine> defines;
    defines.reserve(parameters.defines.size());
    for (CompileParameters::Define const& define : parameters.defines)
    {
        defines.push_back({ define.name, define.value.value_or(std::string{}) });
    }

    return gfx::ShaderCache::get().register_shader(shader, parameters.entry_point, to_slang_stage(parameters.stage), defines);
}

} // namespace ShaderCompiler
