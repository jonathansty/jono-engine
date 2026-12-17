#pragma once

#include <atomic>
#include <mutex>

#include "Graphics/VertexLayout.h"
#include "Graphics/ShaderStage.h"
#include "gfx/shader_cache.h"
#include "gfx/spirv_reflect_lite.h"

namespace Graphics
{

using ShaderRef = std::shared_ptr<class Shader>;
using ShaderConstRef = std::shared_ptr<class Shader const>;

// A shader registered with the RHI ShaderCache. Holds the RHI handle (stable across reloads), the stage and, for
// vertex shaders, the vertex input layout reflected from the SPIR-V. It owns no GPU object: pipelines are built
// from the handle by the RHI.
class Shader final
{
public:
    Shader() = default;
    Shader(ShaderStage type, gfx::ShaderHandle handle, char const* debug_name = nullptr);

    static std::unique_ptr<Shader> create(ShaderStage type, gfx::ShaderHandle handle, char const* debug_name = nullptr);

    // True if the handle is registered and has SPIR-V (i.e. it compiled).
    bool is_valid() const;

    gfx::ShaderHandle get_handle() const { return m_handle; }
    ShaderStage get_type() const { return m_type; }
    std::string const& get_debug_name() const { return m_debug_name; }

    // Vertex shaders: bit N is set if the shader reads vertex input location N (location = VertexLayoutFlags bit
    // index). Always 0 for other stages. Safe to read from any thread, even during a reload.
    VertexLayoutFlags get_usage_flags() const { return VertexLayoutFlags(m_flags.load(std::memory_order_relaxed)); }

    // Reflected vertex inputs (location + format), sorted by location. Copy, so it is safe across reloads.
    std::vector<gfx::SpirvVertexInput> get_vertex_inputs() const;

    // Re-reflects the SPIR-V after the RHI cache reloaded it. Called by the engine ShaderCache.
    void refresh();

private:
    ShaderStage m_type{};
    gfx::ShaderHandle m_handle{};
    std::string m_debug_name;

    std::atomic<u32> m_flags{ 0 };
    mutable std::mutex m_inputs_mutex;
    std::vector<gfx::SpirvVertexInput> m_vertex_inputs;
};

} // namespace Graphics
