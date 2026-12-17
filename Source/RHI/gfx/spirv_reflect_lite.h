#pragma once

#include <span>

#include "gfx/gfx_flags.h"

namespace gfx
{

// One descriptor resource declared by a shader (OpVariable in UniformConstant/Uniform/StorageBuffer).
struct SpirvDescriptorBinding
{
    uint32_t set = 0;
    uint32_t binding = 0;
    BindGroupType type = BindGroupType::UniformBuffer;
    // Array size. 0 means a runtime (unbounded) array.
    uint32_t count = 1;
    // The stage of the module this was found in.
    ShaderStageFlags stages = ShaderStageFlagBits::None;
};

// One vertex shader input attribute.
struct SpirvVertexInput
{
    uint32_t location = 0;
    VertexFormat format = VertexFormat::Float4;
};

struct SpirvReflection
{
    // None for stages ShaderStageFlagBits doesn't cover.
    ShaderStageFlagBits stage = ShaderStageFlagBits::None;
    std::string entry_point;

    // Sorted by (set, binding).
    std::vector<SpirvDescriptorBinding> bindings;
    // Vertex stage only, sorted by location.
    std::vector<SpirvVertexInput> vertex_inputs;
};

// Parses SPIR-V words and fills `out` from the first entry point. Returns false if the words aren't a valid
// module or have no entry point. Limits: no matrix or double vertex inputs, one entry point per module.
bool reflect_spirv(std::span<const uint32_t> words, SpirvReflection& out);

} // namespace gfx
