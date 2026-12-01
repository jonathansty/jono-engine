#pragma once

#include <d3d11.h>
#include <d3d11shader.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

#include "Graphics/VertexLayout.h"
#include "Graphics/ShaderStage.h"
#include "Graphics/GraphicsResourceHandle.h"

class Model;

namespace Graphics
{

using ShaderRef = std::shared_ptr<class Shader>;
using ShaderConstRef = std::shared_ptr<class Shader const>;
class Shader final
{
public:
    Shader() = default;
    Shader(ShaderStage type, u8 const* byte_code, u32 size, char const* debug_name = nullptr);

    ~Shader();

    static std::unique_ptr<Shader> create(ShaderStage type, u8 const* byte_code, u32 size, char const* debug_name = nullptr);

    bool is_valid() const
    {
        return m_shader != nullptr;
    }

    template <typename T>
    ComPtr<T> as() const
    {
        ComPtr<T> result;
        m_shader->QueryInterface(__uuidof(T), reinterpret_cast<void**>(result.GetAddressOf()));
        ASSERT(result);
        return result;
    }

    ComPtr<ID3D11Resource> get_shader() const { return m_shader; }

    GraphicsResourceHandle get_input_layout() const
    {
        ASSERT(m_type == ShaderStage::Vertex);
        ASSERT(m_input_layout.is_valid());
        return m_input_layout;
    }
    VertexLayoutFlags get_usage_flags() const { return m_flags; }

    ShaderStage get_type() const { return m_type; }

    void* get_byte_code() const { return m_byte_code; }
    size_t get_byte_code_length() const { return m_byte_code_length; }

private:
    ShaderStage m_type{};

    ComPtr<ID3D11ShaderReflection> m_reflection;
    ComPtr<ID3D11Resource> m_shader;
    GraphicsResourceHandle m_input_layout;
    VertexLayoutFlags m_flags = VertexLayoutFlags(0);

    void* m_byte_code = nullptr;
    size_t m_byte_code_length = 0;
    friend class Model;
};

} // namespace Graphics
