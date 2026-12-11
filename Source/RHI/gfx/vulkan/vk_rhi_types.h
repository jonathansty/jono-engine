#pragma once

#include "gfx/rhi.h"
#include "vk_rhi_types.h"


template<>
inline vk::ShaderStageFlags gfx::rhi_flag_convert(ShaderStageFlags const& flag)
{
    return ((flag & ShaderStageFlagBits::Vertex) ? vk::ShaderStageFlagBits::eVertex : (vk::ShaderStageFlagBits)0) |
        ((flag & ShaderStageFlagBits::Fragment) ? vk::ShaderStageFlagBits::eFragment : (vk::ShaderStageFlagBits)0) |
        ((flag & ShaderStageFlagBits::Compute) ? vk::ShaderStageFlagBits::eCompute : (vk::ShaderStageFlagBits)0);
}

template<>
inline vk::DescriptorType gfx::rhi_flag_convert(BindGroupType const& type)
{
    switch (type)
    {
    case BindGroupType::StorageBuffer:
        return vk::DescriptorType::eStorageBuffer;
    case BindGroupType::UniformBuffer:
        return vk::DescriptorType::eUniformBuffer;
    case BindGroupType::CombinedImageSampler:
        return vk::DescriptorType::eCombinedImageSampler;
    case BindGroupType::StorageImage:
        return vk::DescriptorType::eStorageImage;
    case BindGroupType::SampledImage:
        return vk::DescriptorType::eSampledImage;
    case BindGroupType::Sampler:
        return vk::DescriptorType::eSampler;
    default:
        assert(false);
        break;
    }
    return {};
}

template<>
inline vk::BufferUsageFlags gfx::rhi_flag_convert(BufferUsageFlags const& usage)
{
    vk::BufferUsageFlags result;
    if (usage & BufferUsageBits::VertexBuffer)        result |= vk::BufferUsageFlagBits::eVertexBuffer;
    if (usage & BufferUsageBits::IndexBuffer)         result |= vk::BufferUsageFlagBits::eIndexBuffer;
    if (usage & BufferUsageBits::StorageBuffer)       result |= vk::BufferUsageFlagBits::eStorageBuffer;
    if (usage & BufferUsageBits::UniformBuffer)       result |= vk::BufferUsageFlagBits::eUniformBuffer;
    if (usage & BufferUsageBits::TransferDst)         result |= vk::BufferUsageFlagBits::eTransferDst;
    if (usage & BufferUsageBits::IndirectBuffer)      result |= vk::BufferUsageFlagBits::eIndirectBuffer;
    if (usage & BufferUsageBits::ShaderDeviceAddress) result |= vk::BufferUsageFlagBits::eShaderDeviceAddress;
    if (usage & BufferUsageBits::TransferSrc)         result |= vk::BufferUsageFlagBits::eTransferSrc;

    // Only available if VK_EXT_DESCRIPTOR_HEAP is enabled.
    if (usage & BufferUsageBits::DescriptorHeap)      result |= vk::BufferUsageFlagBits::eDescriptorHeapEXT;
    return result;
}

template<>
inline VmaAllocationCreateFlags gfx::rhi_flag_convert(BufferAllocationFlags const& usage)
{
    VmaAllocationCreateFlags result = 0;
    if (usage & BufferAllocationBits::HostAccessSequentialWrite) result |= VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
    if (usage & BufferAllocationBits::HostAccessAllowTransfer)   result |= VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT;
    if (usage & BufferAllocationBits::CreateMapped)              result |= VMA_ALLOCATION_CREATE_MAPPED_BIT;
    if (usage & BufferAllocationBits::DedicatedMemory)           result |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    if (usage & BufferAllocationBits::HostAccessRandom)          result |= VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
    return result;
}

template<>
inline vk::PipelineStageFlags2 gfx::rhi_flag_convert(PipelineStageFlags const& stages)
{
    vk::PipelineStageFlags2 result;
    if (stages & PipelineStageBits::TopOfPipe)                result |= vk::PipelineStageFlagBits2::eTopOfPipe;
    if (stages & PipelineStageBits::DrawIndirect)             result |= vk::PipelineStageFlagBits2::eDrawIndirect;
    if (stages & PipelineStageBits::VertexInput)              result |= vk::PipelineStageFlagBits2::eVertexInput;
    if (stages & PipelineStageBits::VertexShader)             result |= vk::PipelineStageFlagBits2::eVertexShader;
    if (stages & PipelineStageBits::TessellationControlShader)result |= vk::PipelineStageFlagBits2::eTessellationControlShader;
    if (stages & PipelineStageBits::TessellationEvalShader)   result |= vk::PipelineStageFlagBits2::eTessellationEvaluationShader;
    if (stages & PipelineStageBits::GeometryShader)           result |= vk::PipelineStageFlagBits2::eGeometryShader;
    if (stages & PipelineStageBits::FragmentShader)           result |= vk::PipelineStageFlagBits2::eFragmentShader;
    if (stages & PipelineStageBits::EarlyFragmentTests)       result |= vk::PipelineStageFlagBits2::eEarlyFragmentTests;
    if (stages & PipelineStageBits::LateFragmentTests)        result |= vk::PipelineStageFlagBits2::eLateFragmentTests;
    if (stages & PipelineStageBits::ColorAttachmentOutput)    result |= vk::PipelineStageFlagBits2::eColorAttachmentOutput;
    if (stages & PipelineStageBits::ComputeShader)            result |= vk::PipelineStageFlagBits2::eComputeShader;
    if (stages & PipelineStageBits::AllTransfer)              result |= vk::PipelineStageFlagBits2::eAllTransfer;
    if (stages & PipelineStageBits::BottomOfPipe)             result |= vk::PipelineStageFlagBits2::eBottomOfPipe;
    if (stages & PipelineStageBits::Host)                     result |= vk::PipelineStageFlagBits2::eHost;
    if (stages & PipelineStageBits::AllGraphics)              result |= vk::PipelineStageFlagBits2::eAllGraphics;
    if (stages & PipelineStageBits::AllCommands)              result |= vk::PipelineStageFlagBits2::eAllCommands;
    return result;
}

template<>
inline vk::AccessFlags2 gfx::rhi_flag_convert(AccessFlags const& access)
{
    vk::AccessFlags2 result;
    if (access & AccessBits::IndirectCommandRead)         result |= vk::AccessFlagBits2::eIndirectCommandRead;
    if (access & AccessBits::IndexRead)                   result |= vk::AccessFlagBits2::eIndexRead;
    if (access & AccessBits::VertexAttributeRead)         result |= vk::AccessFlagBits2::eVertexAttributeRead;
    if (access & AccessBits::UniformRead)                 result |= vk::AccessFlagBits2::eUniformRead;
    if (access & AccessBits::InputAttachmentRead)         result |= vk::AccessFlagBits2::eInputAttachmentRead;
    if (access & AccessBits::ShaderRead)                  result |= vk::AccessFlagBits2::eShaderRead;
    if (access & AccessBits::ShaderWrite)                 result |= vk::AccessFlagBits2::eShaderWrite;
    if (access & AccessBits::ColorAttachmentRead)         result |= vk::AccessFlagBits2::eColorAttachmentRead;
    if (access & AccessBits::ColorAttachmentWrite)        result |= vk::AccessFlagBits2::eColorAttachmentWrite;
    if (access & AccessBits::DepthStencilAttachmentRead)  result |= vk::AccessFlagBits2::eDepthStencilAttachmentRead;
    if (access & AccessBits::DepthStencilAttachmentWrite) result |= vk::AccessFlagBits2::eDepthStencilAttachmentWrite;
    if (access & AccessBits::TransferRead)                result |= vk::AccessFlagBits2::eTransferRead;
    if (access & AccessBits::TransferWrite)               result |= vk::AccessFlagBits2::eTransferWrite;
    if (access & AccessBits::HostRead)                    result |= vk::AccessFlagBits2::eHostRead;
    if (access & AccessBits::HostWrite)                   result |= vk::AccessFlagBits2::eHostWrite;
    if (access & AccessBits::MemoryRead)                  result |= vk::AccessFlagBits2::eMemoryRead;
    if (access & AccessBits::MemoryWrite)                 result |= vk::AccessFlagBits2::eMemoryWrite;
    if (access & AccessBits::ShaderSampledRead)           result |= vk::AccessFlagBits2::eShaderSampledRead;
    if (access & AccessBits::ShaderStorageRead)           result |= vk::AccessFlagBits2::eShaderStorageRead;
    if (access & AccessBits::ShaderStorageWrite)          result |= vk::AccessFlagBits2::eShaderStorageWrite;
    return result;
}

template<>
inline vk::ImageAspectFlags gfx::rhi_flag_convert(ImageAspectFlags const& aspect)
{
    vk::ImageAspectFlags result;
    if (aspect & ImageAspectBits::Color)    result |= vk::ImageAspectFlagBits::eColor;
    if (aspect & ImageAspectBits::Depth)    result |= vk::ImageAspectFlagBits::eDepth;
    if (aspect & ImageAspectBits::Stencil)  result |= vk::ImageAspectFlagBits::eStencil;
    if (aspect & ImageAspectBits::Metadata) result |= vk::ImageAspectFlagBits::eMetadata;
    if (aspect & ImageAspectBits::Plane0)   result |= vk::ImageAspectFlagBits::ePlane0;
    if (aspect & ImageAspectBits::Plane1)   result |= vk::ImageAspectFlagBits::ePlane1;
    if (aspect & ImageAspectBits::Plane2)   result |= vk::ImageAspectFlagBits::ePlane2;
    return result;
}

template<>
inline vk::ImageLayout gfx::rhi_flag_convert(ImageLayout const& layout)
{
    switch (layout)
    {
    case ImageLayout::Undefined:                     return vk::ImageLayout::eUndefined;
    case ImageLayout::General:                       return vk::ImageLayout::eGeneral;
    case ImageLayout::ColorAttachmentOptimal:        return vk::ImageLayout::eColorAttachmentOptimal;
    case ImageLayout::DepthStencilAttachmentOptimal: return vk::ImageLayout::eDepthStencilAttachmentOptimal;
    case ImageLayout::DepthStencilReadOnlyOptimal:   return vk::ImageLayout::eDepthStencilReadOnlyOptimal;
    case ImageLayout::ShaderReadOnlyOptimal:         return vk::ImageLayout::eShaderReadOnlyOptimal;
    case ImageLayout::TransferSrcOptimal:            return vk::ImageLayout::eTransferSrcOptimal;
    case ImageLayout::TransferDstOptimal:            return vk::ImageLayout::eTransferDstOptimal;
    case ImageLayout::Preinitialized:                return vk::ImageLayout::ePreinitialized;
    case ImageLayout::DepthAttachmentOptimal:        return vk::ImageLayout::eDepthAttachmentOptimal;
    case ImageLayout::DepthReadOnlyOptimal:          return vk::ImageLayout::eDepthReadOnlyOptimal;
    case ImageLayout::StencilAttachmentOptimal:      return vk::ImageLayout::eStencilAttachmentOptimal;
    case ImageLayout::StencilReadOnlyOptimal:        return vk::ImageLayout::eStencilReadOnlyOptimal;
    case ImageLayout::ReadOnlyOptimal:               return vk::ImageLayout::eReadOnlyOptimal;
    case ImageLayout::AttachmentOptimal:             return vk::ImageLayout::eAttachmentOptimal;
    case ImageLayout::PresentSrc:                    return vk::ImageLayout::ePresentSrcKHR;
    default: assert(false); return vk::ImageLayout::eUndefined;
    }
}

template<>
inline vk::Format gfx::rhi_flag_convert(ColorFormat const& formats)
{
    switch (formats)
    {
    case ColorFormat::Undefined: return vk::Format::eUndefined;
    case ColorFormat::B8G8R8A8Srgb: return vk::Format::eB8G8R8A8Srgb;
    case ColorFormat::B8G8R8A8Unorm: return vk::Format::eB8G8R8A8Unorm;
    case ColorFormat::D16UnormS8Uint: return vk::Format::eD16UnormS8Uint;
    case ColorFormat::D24UnormS8Uint: return vk::Format::eD24UnormS8Uint;
    case ColorFormat::D32SfloatS8Uint: return vk::Format::eD32SfloatS8Uint;
    case ColorFormat::R8G8B8A8Srgb: return vk::Format::eR8G8B8A8Srgb;
    case ColorFormat::R8G8B8A8Unorm: return vk::Format::eR8G8B8A8Unorm;
    case ColorFormat::R16G16B16A16Sfloat: return vk::Format::eR16G16B16A16Sfloat;
    case ColorFormat::R32G32B32A32Sfloat: return vk::Format::eR32G32B32A32Sfloat;
    case ColorFormat::R32Uint: return vk::Format::eR32Uint;
    case ColorFormat::R8G8Unorm: return vk::Format::eR8G8Unorm;
    case ColorFormat::R16G16Uint: return vk::Format::eR16G16Uint;
    case ColorFormat::R32Sfloat: return vk::Format::eR32Sfloat;
    case ColorFormat::R16Unorm: return vk::Format::eR16Unorm;
    case ColorFormat::D16Unorm: return vk::Format::eD16Unorm;
    case ColorFormat::D32Sfloat: return vk::Format::eD32Sfloat;
    default:
        assert(false && "Undefined format!");
        return vk::Format::eUndefined;
    }
}

template<>
inline vk::Format gfx::rhi_flag_convert(VertexFormat const& format)
{
    switch (format)
    {
    case VertexFormat::Float2:     return vk::Format::eR32G32Sfloat;
    case VertexFormat::Float3:     return vk::Format::eR32G32B32Sfloat;
    case VertexFormat::Float4:     return vk::Format::eR32G32B32A32Sfloat;
    case VertexFormat::UByte4Norm: return vk::Format::eR8G8B8A8Unorm;
    case VertexFormat::Float:      return vk::Format::eR32Sfloat;
    case VertexFormat::Uint:       return vk::Format::eR32Uint;
    case VertexFormat::Uint2:      return vk::Format::eR32G32Uint;
    case VertexFormat::Uint3:      return vk::Format::eR32G32B32Uint;
    case VertexFormat::Uint4:      return vk::Format::eR32G32B32A32Uint;
    case VertexFormat::Sint:       return vk::Format::eR32Sint;
    case VertexFormat::Sint2:      return vk::Format::eR32G32Sint;
    case VertexFormat::Sint3:      return vk::Format::eR32G32B32Sint;
    case VertexFormat::Sint4:      return vk::Format::eR32G32B32A32Sint;
    default:
        assert(false && "Undefined vertex format!");
        return vk::Format::eUndefined;
    }
}

template<>
inline vk::Filter gfx::rhi_flag_convert(SamplerFilter const& filter)
{
    switch (filter)
    {
    case SamplerFilter::Nearest: return vk::Filter::eNearest;
    case SamplerFilter::Linear:  return vk::Filter::eLinear;
    default: assert(false); return vk::Filter::eLinear;
    }
}

template<>
inline vk::SamplerMipmapMode gfx::rhi_flag_convert(SamplerMipmapMode const& mode)
{
    switch (mode)
    {
    case SamplerMipmapMode::Nearest: return vk::SamplerMipmapMode::eNearest;
    case SamplerMipmapMode::Linear:  return vk::SamplerMipmapMode::eLinear;
    default: assert(false); return vk::SamplerMipmapMode::eLinear;
    }
}

template<>
inline vk::SamplerAddressMode gfx::rhi_flag_convert(SamplerAddressMode const& mode)
{
    switch (mode)
    {
    case SamplerAddressMode::Repeat:         return vk::SamplerAddressMode::eRepeat;
    case SamplerAddressMode::MirroredRepeat: return vk::SamplerAddressMode::eMirroredRepeat;
    case SamplerAddressMode::ClampToEdge:    return vk::SamplerAddressMode::eClampToEdge;
    case SamplerAddressMode::ClampToBorder:  return vk::SamplerAddressMode::eClampToBorder;
    default: assert(false); return vk::SamplerAddressMode::eRepeat;
    }
}

template<>
inline vk::BorderColor gfx::rhi_flag_convert(SamplerBorderColor const& color)
{
    switch (color)
    {
    case SamplerBorderColor::TransparentBlack: return vk::BorderColor::eFloatTransparentBlack;
    case SamplerBorderColor::OpaqueBlack:      return vk::BorderColor::eFloatOpaqueBlack;
    case SamplerBorderColor::OpaqueWhite:      return vk::BorderColor::eFloatOpaqueWhite;
    default: assert(false); return vk::BorderColor::eFloatOpaqueBlack;
    }
}

template<>
inline vk::CompareOp gfx::rhi_flag_convert(CompareOp const& op)
{
    switch (op)
    {
    case CompareOp::Never:          return vk::CompareOp::eNever;
    case CompareOp::Less:           return vk::CompareOp::eLess;
    case CompareOp::Equal:          return vk::CompareOp::eEqual;
    case CompareOp::LessOrEqual:    return vk::CompareOp::eLessOrEqual;
    case CompareOp::Greater:        return vk::CompareOp::eGreater;
    case CompareOp::NotEqual:       return vk::CompareOp::eNotEqual;
    case CompareOp::GreaterOrEqual: return vk::CompareOp::eGreaterOrEqual;
    case CompareOp::Always:         return vk::CompareOp::eAlways;
    default: assert(false); return vk::CompareOp::eNever;
    }
}

template<>
inline vk::ImageUsageFlags gfx::rhi_flag_convert(ImageUsageFlags const& usage)
{
    vk::ImageUsageFlags result;
    if (usage & ImageUsageFlagBits::TransferSrc)            result |= vk::ImageUsageFlagBits::eTransferSrc;
    if (usage & ImageUsageFlagBits::TransferDst)            result |= vk::ImageUsageFlagBits::eTransferDst;
    if (usage & ImageUsageFlagBits::Sampled)                result |= vk::ImageUsageFlagBits::eSampled;
    if (usage & ImageUsageFlagBits::Storage)                result |= vk::ImageUsageFlagBits::eStorage;
    if (usage & ImageUsageFlagBits::ColorAttachment)        result |= vk::ImageUsageFlagBits::eColorAttachment;
    if (usage & ImageUsageFlagBits::DepthStencilAttachment) result |= vk::ImageUsageFlagBits::eDepthStencilAttachment;
    //if (usage & ImageUsageBits::TransientAttachment)      result |= vk::ImageUsageFlagBits::eTransientAttachment;
    if (usage & ImageUsageFlagBits::InputAttachment)        result |= vk::ImageUsageFlagBits::eInputAttachment;
    return result;
}

