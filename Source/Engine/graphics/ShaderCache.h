#pragma once

#include <mutex>

#include "core/singleton.h"
#include "ShaderCompiler.h"
#include "Shader.h"

namespace Graphics
{
class Shader;

struct ShaderCreateParams
{
    std::string path;
    ShaderCompiler::CompileParameters params;

    static ShaderCreateParams create(std::string const& path, ShaderStage stage, std::string const& entry)
    {
        ShaderCreateParams parameters{};
        parameters.params.entry_point = entry;
        parameters.params.stage = stage;
        parameters.path = path;

        return parameters;
    }
    static ShaderCreateParams compute_shader(std::string const& path)
    {
        return create(path, ShaderStage::Compute, "main");
    }
    static ShaderCreateParams pixel_shader(std::string const& path)
    {
        return create(path, ShaderStage::Pixel, "main");
    }
    static ShaderCreateParams vertex_shader(std::string const& path)
    {
        return create(path, ShaderStage::Vertex, "main");
    }
};
} // namespace Graphics

template <>
struct std::hash<Graphics::ShaderCreateParams>
{
    std::size_t operator()(Graphics::ShaderCreateParams const& params) const noexcept
    {
        size_t name_hash = std::hash<std::string>{}(params.path);

        size_t params_hash = std::hash<ShaderCompiler::CompileParameters>{}(params.params);
        Hash::combine(name_hash, params_hash);
        return name_hash;
    }
};

namespace Graphics
{

inline bool operator==(ShaderCreateParams const& lhs, ShaderCreateParams const& rhs)
{
    return lhs.path == rhs.path && lhs.params == rhs.params;
}

// Engine-level shader cache: maps (path, entry, stage, defines) to a Shader object wrapping an RHI ShaderHandle.
// The RHI gfx::ShaderCache does the Slang compile and owns the SPIR-V; it must be initialised
// (gfx::ShaderCache::get().init()) before the first find_or_create.
//
// Thread safety: every public method takes m_mutex, so loader threads and the render thread may call any of
// them concurrently. Lock order is always engine mutex -> RHI cache mutex, never the reverse.
class ENGINE_API ShaderCache final : public TSingleton<ShaderCache, true>
{
public:
    ShaderCache() = default;

    ~ShaderCache() override
    {
        clear();
    }

    // Returns the cached shader, or registers/compiles it. Returns nullptr if it failed to compile (the failed
    // shader stays cached, so reload() can fix it).
    std::shared_ptr<Shader> find_or_create(ShaderCreateParams const& params);

    // Recompiles only shaders whose source or imported dependencies changed on disk, re-reflects
    // matching Shader objects, and rebuilds affected RHI pipelines. Must be called while the
    // graphics thread is idle. Returns the number of shaders reloaded.
    size_t reload_changed();

    // Recompiles every shader in the RHI cache (all-or-nothing: on failure the old SPIR-V is kept) and
    // re-reflects every Shader, then rebuilds all RHI pipelines. Must be called while the graphics thread is idle.
    bool reload_all();

    // The RHI has no per-shader reload, so this recompiles everything like reload_all(), after checking params is cached.
    bool reload(ShaderCreateParams const& params);

    // Drops the engine-side Shader objects (the RHI keeps the SPIR-V).
    void clear();

    // Copy of the cache contents for debug UI (replaces direct access to m_shaders).
    std::vector<std::pair<ShaderCreateParams, std::shared_ptr<Shader>>> snapshot() const;

private:
    mutable std::mutex m_mutex;
    std::unordered_map<ShaderCreateParams, std::shared_ptr<Shader>> m_shaders;
};

} // namespace Graphics
