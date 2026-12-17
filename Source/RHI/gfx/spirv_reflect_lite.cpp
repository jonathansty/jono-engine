#include "rhi.pch.h"
#include "gfx/spirv_reflect_lite.h"

#include <spirv/unified1/spirv.hpp>

#include <cstring>
#include <tuple>
#include <unordered_map>

namespace gfx
{
namespace
{

struct TypeInfo
{
    spv::Op op = spv::OpNop;
    uint32_t base = 0;   // element / pointee / sampled-type id
    uint32_t count = 0;  // vector component count, array length id, int/float width
    uint32_t sign = 0;   // OpTypeInt signedness
    uint32_t sampled = 0; // OpTypeImage: 1 sampled, 2 storage
    spv::StorageClass storage = spv::StorageClassMax;
};

struct DecorationInfo
{
    uint32_t set = 0;
    uint32_t binding = 0;
    uint32_t location = ~0u;
    bool block = false;
    bool buffer_block = false;
    bool builtin = false;
};

struct VariableInfo
{
    uint32_t id = 0;
    uint32_t type = 0; // pointer type id
    spv::StorageClass storage = spv::StorageClassMax;
};

// Returns the vertex format for a scalar/vector type, false if unsupported.
bool to_vertex_format(TypeInfo const& type, std::unordered_map<uint32_t, TypeInfo> const& types, VertexFormat& out)
{
    TypeInfo scalar = type;
    uint32_t components = 1;
    if (type.op == spv::OpTypeVector)
    {
        components = type.count;
        auto it = types.find(type.base);
        if (it == types.end())
            return false;
        scalar = it->second;
    }
    if (components < 1 || components > 4 || scalar.count != 32)
        return false;

    // Rows: float, uint, sint. Columns: 1..4 components.
    static constexpr VertexFormat formats[3][4] = {
        { VertexFormat::Float, VertexFormat::Float2, VertexFormat::Float3, VertexFormat::Float4 },
        { VertexFormat::Uint, VertexFormat::Uint2, VertexFormat::Uint3, VertexFormat::Uint4 },
        { VertexFormat::Sint, VertexFormat::Sint2, VertexFormat::Sint3, VertexFormat::Sint4 },
    };
    if (scalar.op == spv::OpTypeFloat)
        out = formats[0][components - 1];
    else if (scalar.op == spv::OpTypeInt)
        out = formats[scalar.sign ? 2 : 1][components - 1];
    else
        return false;
    return true;
}

} // namespace

bool reflect_spirv(std::span<const uint32_t> words, SpirvReflection& out)
{
    out = {};
    if (words.size() < 5 || words[0] != spv::MagicNumber)
        return false;

    std::unordered_map<uint32_t, TypeInfo> types;
    std::unordered_map<uint32_t, DecorationInfo> decorations;
    std::unordered_map<uint32_t, uint32_t> constants;
    std::vector<VariableInfo> variables;
    bool has_entry_point = false;

    for (size_t i = 5; i < words.size();)
    {
        uint32_t const word_count = words[i] >> 16;
        spv::Op const op = static_cast<spv::Op>(words[i] & 0xffff);
        if (word_count == 0 || i + word_count > words.size())
            return false;
        uint32_t const* w = &words[i];

        switch (op)
        {
        case spv::OpEntryPoint:
            if (!has_entry_point && word_count >= 4)
            {
                has_entry_point = true;
                switch (static_cast<spv::ExecutionModel>(w[1]))
                {
                case spv::ExecutionModelVertex:   out.stage = ShaderStageFlagBits::Vertex; break;
                case spv::ExecutionModelFragment: out.stage = ShaderStageFlagBits::Fragment; break;
                case spv::ExecutionModelGLCompute: out.stage = ShaderStageFlagBits::Compute; break;
                default: break;
                }
                // Name is a nul-terminated UTF-8 string packed into words, starting at w[3].
                char const* name = reinterpret_cast<char const*>(w + 3);
                size_t const max_len = (word_count - 3) * sizeof(uint32_t);
                out.entry_point.assign(name, strnlen(name, max_len));
            }
            break;
        case spv::OpDecorate:
        {
            DecorationInfo& d = decorations[w[1]];
            switch (static_cast<spv::Decoration>(w[2]))
            {
            case spv::DecorationDescriptorSet: d.set = w[3]; break;
            case spv::DecorationBinding:       d.binding = w[3]; break;
            case spv::DecorationLocation:      d.location = w[3]; break;
            case spv::DecorationBlock:         d.block = true; break;
            case spv::DecorationBufferBlock:   d.buffer_block = true; break;
            case spv::DecorationBuiltIn:       d.builtin = true; break;
            default: break;
            }
            break;
        }
        case spv::OpTypeInt:          types[w[1]] = { op, 0, w[2], w[3] }; break;
        case spv::OpTypeFloat:        types[w[1]] = { op, 0, w[2] }; break;
        case spv::OpTypeVector:       types[w[1]] = { op, w[2], w[3] }; break;
        case spv::OpTypeStruct:
        case spv::OpTypeSampler:      types[w[1]] = { op }; break;
        case spv::OpTypeImage:        types[w[1]] = { op, w[2], 0, 0, w[7] }; break;
        case spv::OpTypeSampledImage: types[w[1]] = { op, w[2] }; break;
        case spv::OpTypeArray:        types[w[1]] = { op, w[2], w[3] }; break;
        case spv::OpTypeRuntimeArray: types[w[1]] = { op, w[2] }; break;
        case spv::OpTypePointer:      types[w[1]] = { op, w[3], 0, 0, 0, static_cast<spv::StorageClass>(w[2]) }; break;
        case spv::OpConstant:         constants[w[2]] = w[3]; break;
        case spv::OpVariable:         variables.push_back({ w[2], w[1], static_cast<spv::StorageClass>(w[3]) }); break;
        default: break;
        }
        i += word_count;
    }

    if (!has_entry_point)
        return false;

    for (VariableInfo const& var : variables)
    {
        auto ptr_it = types.find(var.type);
        if (ptr_it == types.end())
            continue;
        TypeInfo const& pointee_ref = types[ptr_it->second.base];
        uint32_t pointee_id = ptr_it->second.base;
        DecorationInfo const deco = decorations.contains(var.id) ? decorations[var.id] : DecorationInfo{};

        if (var.storage == spv::StorageClassInput)
        {
            if (out.stage != ShaderStageFlagBits::Vertex || deco.builtin || deco.location == ~0u)
                continue;
            VertexFormat format;
            if (to_vertex_format(pointee_ref, types, format))
                out.vertex_inputs.push_back({ deco.location, format });
            continue;
        }

        if (var.storage != spv::StorageClassUniformConstant && var.storage != spv::StorageClassUniform && var.storage != spv::StorageClassStorageBuffer)
            continue;

        // Peel arrays: the descriptor count is the product of the lengths, 0 for a runtime array.
        uint32_t count = 1;
        TypeInfo type = pointee_ref;
        while (type.op == spv::OpTypeArray || type.op == spv::OpTypeRuntimeArray)
        {
            if (type.op == spv::OpTypeRuntimeArray)
                count = 0;
            else if (count != 0)
                count *= constants.contains(type.count) ? constants[type.count] : 1;
            pointee_id = type.base;
            type = types[pointee_id];
        }

        SpirvDescriptorBinding binding{ deco.set, deco.binding, BindGroupType::UniformBuffer, count, out.stage };
        switch (type.op)
        {
        case spv::OpTypeStruct:
        {
            DecorationInfo const& struct_deco = decorations[pointee_id];
            bool const is_ssbo = var.storage == spv::StorageClassStorageBuffer || struct_deco.buffer_block;
            binding.type = is_ssbo ? BindGroupType::StorageBuffer : BindGroupType::UniformBuffer;
            break;
        }
        case spv::OpTypeImage:        binding.type = type.sampled == 2 ? BindGroupType::StorageImage : BindGroupType::SampledImage; break;
        case spv::OpTypeSampledImage: binding.type = BindGroupType::CombinedImageSampler; break;
        case spv::OpTypeSampler:      binding.type = BindGroupType::Sampler; break;
        default: continue;
        }
        out.bindings.push_back(binding);
    }

    std::ranges::sort(out.bindings, [](auto const& a, auto const& b) { return std::tie(a.set, a.binding) < std::tie(b.set, b.binding); });
    std::ranges::sort(out.vertex_inputs, [](auto const& a, auto const& b) { return a.location < b.location; });
    return true;
}

} // namespace gfx
