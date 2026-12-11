#pragma once

#include "Graphics/ShaderStage.h"
#include "gfx/shader_cache.h"

// Thin adapter between the engine's shader description and the RHI ShaderCache (Slang -> SPIR-V).
// There is no D3D/FXC path any more: the RHI cache does the compiling, caches the SPIR-V on disk and
// serialises all of its calls with its own mutex.
namespace ShaderCompiler
{

// Kept so existing call sites keep compiling. Slang ignores these for now; debug info and optimisation
// levels would be set on the RHI session if they are ever needed.
enum class CompilerFlags : u32
{
    None = 0,
    CompileDebug = 1 << 0,
};
ENUM_BITFLAGS(CompilerFlags);

struct CompileParameters
{
    struct Define
    {
        std::string name;
        std::optional<std::string> value;
    };

    ShaderStage stage = ShaderStage(0);
    CompilerFlags flags = CompilerFlags::None;

    // Slang entry point name. Stage comes from `stage` (checked against the entry point's [shader("...")]).
    std::string entry_point = "main";
    std::vector<Define> defines;
};

inline bool operator==(CompileParameters::Define const& lhs, CompileParameters::Define const& rhs)
{
    return lhs.name == rhs.name && lhs.value == rhs.value;
}

inline bool operator==(CompileParameters const& lhs, CompileParameters const& rhs)
{
    return lhs.entry_point == rhs.entry_point && lhs.defines == rhs.defines && lhs.flags == rhs.flags && lhs.stage == rhs.stage;
}

// Maps the engine stage to the Slang stage. Stages the RHI doesn't support map to SLANG_STAGE_NONE.
SlangStage to_slang_stage(ShaderStage stage);

// Registers (and, the first time, compiles) the shader with the RHI ShaderCache. Returns a valid handle even
// if the compile failed (the RHI keeps the entry so a reload can fix it): check the SPIR-V is non-empty.
// Returns an invalid handle only if the file path is empty.
gfx::ShaderHandle compile(char const* shader, CompileParameters const& parameters);

} // namespace ShaderCompiler

template <>
struct std::hash<ShaderCompiler::CompileParameters>
{
    std::size_t operator()(ShaderCompiler::CompileParameters const& params) const noexcept
    {
        size_t h = 0;
        Hash::combine(h, Hash::fnv1a(params.flags));
        Hash::combine(h, Hash::fnv1a(params.stage));
        for (ShaderCompiler::CompileParameters::Define const& define : params.defines)
        {
            Hash::combine(h, Hash::fnv1a(define.name));

            if (define.value.has_value())
            {
                Hash::combine(h, Hash::fnv1a(define.value.value()));
            }
        }
        Hash::combine(h, Hash::fnv1a(params.entry_point));
        return h;
    }
};
