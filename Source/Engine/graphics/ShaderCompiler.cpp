#include "engine.pch.h"
#include "ShaderCompiler.h"

#include <d3dcompiler.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

#include "core/Logging.h"
#include "core/PlatformIO.h"

namespace ShaderCompiler
{

bool compile(char const* shader, CompileParameters const& parameters, std::vector<u8>& out_bytecode)
{
    LOG_VERBOSE(Graphics, "[SHDRCMP] {}", shader);

    auto io = IO::get();
    if (IO::IFileRef file = io->open_file(shader, IO::Mode::Read); file)
    {
        file->seek(0, IO::SeekMode::FromEnd);
        u64 file_size = file->tell();
        file->seek(0, IO::SeekMode::FromBeginning);

        char* data = static_cast<char*>(malloc(file_size + 1));
        memset(data, 0, file_size + 1);
        u32 bytes_read = file->read(data, static_cast<u32>(file_size));

        std::vector<D3D_SHADER_MACRO> defines = {};

        ID3DBlob* shadercode_result = nullptr;
        ID3DBlob* errors = nullptr;

        std::vector<D3D_SHADER_MACRO> macros;
        std::transform(parameters.defines.begin(), parameters.defines.end(), std::back_inserter(macros),
            [](CompileParameters::Define const& define)
            {
                D3D_SHADER_MACRO macro{};
                if (define.value.has_value())
                {
                    macro.Definition = define.value.value().c_str();
                }
                macro.Name = define.name.c_str();
                return macro;
            });

        if (any(parameters.stage & ShaderStage::Vertex))
        {
            D3D_SHADER_MACRO macro;
            macro.Definition = "1";
            macro.Name = "_VERTEX";
            macros.push_back(macro);
        }

        if (any(parameters.stage & ShaderStage::Pixel))
        {
            D3D_SHADER_MACRO macro;
            macro.Definition = "1";
            macro.Name = "_PIXEL";
            macros.push_back(macro);
        }

        macros.push_back({});

        std::string entry_point = parameters.entry_point;
        std::string target = get_target(parameters.stage);

        ComPtr<ID3DBlob> preprocessed_data;
        ComPtr<ID3DBlob> error_data;
        HRESULT result = D3DPreprocess(data, bytes_read, shader, macros.data(), D3D_COMPILE_STANDARD_FILE_INCLUDE, preprocessed_data.ReleaseAndGetAddressOf(), error_data.ReleaseAndGetAddressOf());
        if (FAILED(result))
        {
            std::string messages{};
            if (error_data)
            {
                messages = { static_cast<char const*>(error_data->GetBufferPointer()) };
            }

            LOG_ERROR(Graphics, "Shader preprocess failed with the following message: {}", messages);
            free(data);
            return false;
        }

        // std::string preprocessed_fn = fmt::format("Intermediate/{}.preprocessed", shader);
        // auto f = io->open(preprocessed_fn.c_str(), IO::Mode::Write, false);
        // if(f)
        //{
        //	f->write(preprocessed_data->GetBufferPointer(), static_cast<u32>(preprocessed_data->GetBufferSize()));
        // }

        result = D3DCompile(preprocessed_data->GetBufferPointer(), preprocessed_data->GetBufferSize(), shader, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entry_point.c_str(), target.c_str(), static_cast<u32>(parameters.flags), static_cast<u32>(parameters.effect_flags), &shadercode_result, &errors);
        free(data);

        if (FAILED(result))
        {
            std::string messages{ static_cast<char const*>(errors->GetBufferPointer()) };
            LOG_ERROR(Graphics, "Shader compile failed with the following message: {}", messages);
            return false;
        }

        // Copy the byte code result to the output buffer
        u8* d = static_cast<u8*>(shadercode_result->GetBufferPointer());
        u32 s = static_cast<u32>(shadercode_result->GetBufferSize());

        out_bytecode.resize(s);
        memcpy(out_bytecode.data(), d, s);
        return true;
    }

    LOG_ERROR(Graphics, "Shader compile failed with reading the input shader file: {}", shader);
    return false;
}

} // namespace ShaderCompiler
