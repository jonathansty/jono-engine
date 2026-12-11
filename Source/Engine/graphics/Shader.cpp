#include "engine.pch.h"
#include "Shader.h"

#include "core/Logging.h"

namespace Graphics
{

Shader::Shader(ShaderStage type, gfx::ShaderHandle handle, char const* debug_name)
  : m_type(type)
  , m_handle(handle)
  , m_debug_name(debug_name ? debug_name : "")
{
    refresh();
}

std::unique_ptr<Shader> Shader::create(ShaderStage type, gfx::ShaderHandle handle, char const* debug_name)
{
    return std::make_unique<Shader>(type, handle, debug_name);
}

bool Shader::is_valid() const
{
    return m_handle.is_valid() && !gfx::ShaderCache::get().get_spirv(m_handle).empty();
}

std::vector<gfx::SpirvVertexInput> Shader::get_vertex_inputs() const
{
    std::scoped_lock lock(m_inputs_mutex);
    return m_vertex_inputs;
}

void Shader::refresh()
{
    if (!m_handle.is_valid())
        return;

    std::span<const uint32_t> spirv = gfx::ShaderCache::get().get_spirv(m_handle);
    if (spirv.empty())
        return; // Failed compile: keep the last reflection.

    if (m_type != ShaderStage::Vertex)
        return;

    gfx::SpirvReflection reflection;
    if (!gfx::reflect_spirv(spirv, reflection))
    {
        LOG_ERROR(Graphics, "Failed to reflect SPIR-V of shader \"{}\"", m_debug_name);
        return;
    }

    // Location N == VertexLayoutFlags bit N (see VertexLayout.h). Anything beyond the last flag is not a mesh stream.
    constexpr u32 k_max_location = 14;
    u32 flags = 0;
    for (gfx::SpirvVertexInput const& input : reflection.vertex_inputs)
    {
        if (input.location < k_max_location)
        {
            flags |= 1u << input.location;
        }
        else
        {
            LOG_WARNING(Graphics, "Shader \"{}\" reads vertex input location {} which has no VertexLayoutFlags bit", m_debug_name, input.location);
        }
    }

    {
        std::scoped_lock lock(m_inputs_mutex);
        m_vertex_inputs = std::move(reflection.vertex_inputs);
    }
    m_flags.store(flags, std::memory_order_relaxed);
}

} // namespace Graphics
