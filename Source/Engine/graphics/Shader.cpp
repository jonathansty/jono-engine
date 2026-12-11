#include "engine.pch.h"
#include "Shader.h"

#include <d3dcompiler.h>

#include "Graphics.h"
#include "core/ModelResource.h"

#include "Graphics/RenderInterface.h"
#include "Graphics/VertexLayout.h"

namespace Graphics
{

Shader::Shader(ShaderStage type, u8 const* byte_code, u32 size, char const* debug_name)
  : m_type(type)
{
    // #TODO: Replace with RI
    // Think about dx12 and pipeline based APIs, these require shaders to be specified as part of the PSO
    if (!get_ri())
        return;

    ComPtr<ID3D11Device> ri = get_ri()->get_dx11_device();
    switch (type)
    {
        case ShaderStage::Vertex:
            ENSURE_HR(ri->CreateVertexShader(byte_code, size, nullptr, reinterpret_cast<ID3D11VertexShader**>(m_shader.GetAddressOf())));
            break;
        case ShaderStage::Pixel:
            ENSURE_HR(ri->CreatePixelShader(byte_code, size, nullptr, reinterpret_cast<ID3D11PixelShader**>(m_shader.GetAddressOf())));
            break;
        case ShaderStage::Compute:
            ENSURE_HR(ri->CreateComputeShader(byte_code, size, nullptr, reinterpret_cast<ID3D11ComputeShader**>(m_shader.GetAddressOf())));
            break;
        default:
            throw new std::exception("ShaderType not supported!");
    }

    if (m_shader)
    {
        Helpers::set_debug_object_name(m_shader.Get(), debug_name ? debug_name : __FILE__);
    }

    D3DReflect(byte_code, size, IID_ID3D11ShaderReflection, &m_reflection);

    if ((type & ShaderStage::Vertex) == ShaderStage::Vertex)
    {
        D3D11_SHADER_DESC desc{};
        m_reflection->GetDesc(&desc);

        UINT params = desc.InputParameters;

        VertexLayoutFlags flags = VertexLayoutFlags(0);

        std::vector<D3D11_INPUT_ELEMENT_DESC> inputs{};
        inputs.resize(params);
        for (u32 i = 0; i < params; ++i)
        {
            D3D11_SIGNATURE_PARAMETER_DESC param_desc{};
            m_reflection->GetInputParameterDesc(i, &param_desc);

            inputs[i].SemanticName = param_desc.SemanticName;
            inputs[i].SemanticIndex = param_desc.SemanticIndex;
            inputs[i].InputSlot = D3D11_INPUT_PER_VERTEX_DATA;
            inputs[i].AlignedByteOffset = D3D11_APPEND_ALIGNED_ELEMENT;
            inputs[i].InstanceDataStepRate = 0;

            // Determine the right vertex layout flags for this shader
            if (strstr(param_desc.SemanticName, "SV_Position") || strstr(param_desc.SemanticName, "POSITION"))
            {
                flags |= VertexLayoutFlags::Position;
            }
            else if (strstr(param_desc.SemanticName, "NORMAL"))
            {
                flags |= VertexLayoutFlags::Normal;
            }
            else if (strstr(param_desc.SemanticName, "TANGENT"))
            {
                flags |= VertexLayoutFlags::Tangent0 << param_desc.SemanticIndex;
            }
            else if (strstr(param_desc.SemanticName, "COLOR"))
            {
                flags |= VertexLayoutFlags::Colour0 << param_desc.SemanticIndex;
            }
            else if (strstr(param_desc.SemanticName, "UV"))
            {
                flags |= VertexLayoutFlags::UV0 << param_desc.SemanticIndex;
            }

            // Determine the required format
            if (param_desc.ComponentType == D3D_REGISTER_COMPONENT_FLOAT32)
            {
                if (param_desc.Mask == 0b1111)
                {
                    inputs[i].Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
                }
                if (param_desc.Mask == 0b111)
                {
                    inputs[i].Format = DXGI_FORMAT_R32G32B32_FLOAT;
                }

                if (param_desc.Mask == 0b0011)
                {
                    inputs[i].Format = DXGI_FORMAT_R32G32_FLOAT;
                }
            }
            else if (param_desc.ComponentType == D3D10_REGISTER_COMPONENT_UINT32)
            {
                if (param_desc.Mask == 0b1)
                {
                    inputs[i].Format = DXGI_FORMAT_R32_UINT;
                }
            }
            else
            {
                LOG_WARNING(Graphics, "Shader provides semantics that are not properly supported.");
            }
        }
        m_input_layout = get_ri()->create_input_layout(inputs, const_cast<u8*>(byte_code), size);
        m_flags = flags;
    }
    m_byte_code = malloc(size);
    memcpy(m_byte_code, byte_code, size);
    m_byte_code_length = size;
}

Shader::~Shader()
{
    get_ri()->release_resource(m_input_layout);

    if (m_byte_code)
    {
        free(m_byte_code);
        m_byte_code = nullptr;
    }
}

std::unique_ptr<Shader> Shader::create(ShaderStage type, u8 const* byte_code, u32 size, char const* debug_name)
{
    return std::make_unique<Shader>(type, byte_code, size, debug_name);
}

} // namespace Graphics