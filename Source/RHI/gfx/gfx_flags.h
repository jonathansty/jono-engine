#pragma once

namespace gfx
{

template<typename T>
using Flags = vk::Flags<T>;

// RHI agnostic color formats.
#include <cstdint>

enum class ColorFormat
{
	Undefined = 0,
	B8G8R8A8Srgb,
	B8G8R8A8Unorm,
	R8G8B8A8Srgb,
	R8G8B8A8Unorm,

	// HDR formats
    R16G16B16A16Sfloat,
    R32G32B32A32Sfloat,

	// Depth formats
	D16UnormS8Uint,
	D24UnormS8Uint,
	D32SfloatS8Uint,

	// Added for the Vulkan port (appended to keep existing values stable)
	R32Uint,
	R8G8Unorm,
	R16G16Uint,
	R32Sfloat,
	R16Unorm,
	D16Unorm,
	D32Sfloat
};

// What happens to an attachment's contents at the start / end of a render pass.
enum class LoadOp  { Load, Clear, DontCare };
enum class StoreOp { Store, DontCare };

// Index element type for bind_index_buffer.
enum class IndexType { U16, U32 };

// Format of one vertex attribute as it is stored in the vertex buffer.
enum class VertexFormat
{
	Float2,
	Float3,
	Float4,
	// 4 bytes, each mapped from [0, 255] to [0.0, 1.0] when read by the shader.
	UByte4Norm,
	// Added for SPIR-V reflection: 32-bit scalars and vectors.
	Float,
	Uint, Uint2, Uint3, Uint4,
	Sint, Sint2, Sint3, Sint4,
};

enum class CullMode : uint32_t
{
	None,
	Front,
	Back,
};

enum class FrontFace : uint32_t
{
	CounterClockwise,
	Clockwise,
};

enum class PrimitiveTopology : uint32_t
{
	TriangleList,
	LineList,
	PointList,
};

// Blend state applied to every colour attachment of a pipeline.
enum class BlendPreset : uint32_t
{
	// No blending.
	Opaque,
	// src * src_a + dst * (1 - src_a)
	Alpha,
	// src * src_a + dst
	Additive,
	// src + dst * (1 - src_a)
	Premultiplied,
};

enum class VertexInputRate : uint32_t
{
	Vertex,
	Instance,
};

// Colour write mask bits, one per channel. Used as a plain uint8_t in PipelineDesc.
namespace ColorWriteMask
{
	inline constexpr uint8_t R = 1, G = 2, B = 4, A = 8, All = 15;
}

// Implements the bit operators for an enum
#define ENUM_BIT_OPERATORS(enum_type_name) \
inline enum_type_name operator|(enum_type_name lhs, enum_type_name rhs)\
{\
    return static_cast<enum_type_name>(static_cast<std::underlying_type<enum_type_name>::type>(lhs) | static_cast<std::underlying_type<enum_type_name>::type>(rhs));\
}\
inline enum_type_name operator&(enum_type_name lhs, enum_type_name rhs)\
{\
    return static_cast<enum_type_name>(static_cast<std::underlying_type<enum_type_name>::type>(lhs) & static_cast<std::underlying_type<enum_type_name>::type>(rhs));\
}\
inline bool any(enum_type_name const& value, enum_type_name const& flags) \
{\
    return (static_cast<std::underlying_type<enum_type_name>::type>(value) & static_cast<std::underlying_type<enum_type_name>::type>(flags)) != 0;\
}

// Implemented in RHI to provide template specific overrides. If this is instantiated the conversion does not exist!
template<typename TargetType, typename SourceType>
TargetType rhi_flag_convert(SourceType const&) { static_assert(false, "Unsupported flag type conversion!"); }

template<typename TargetType, typename SourceType>
TargetType rhi_convert(SourceType const& value) { static_assert(false, "Unsupported type conversion!"); }

enum class BufferUsageBits : uint32_t
{
	None = 0,
	VertexBuffer        = 1 << 0,
	IndexBuffer         = 1 << 1,
	StorageBuffer       = 1 << 2,
	UniformBuffer       = 1 << 3,
	TransferDst         = 1 << 4,
	IndirectBuffer      = 1 << 5,
	ShaderDeviceAddress = 1 << 6,
	TransferSrc         = 1 << 7,
	DescriptorHeap      = 1 << 8
};
using BufferUsageFlags = Flags<BufferUsageBits>;
ENUM_BIT_OPERATORS(BufferUsageBits);

enum class BufferAllocationBits : uint32_t
{
	None = 0,
	HostAccessSequentialWrite = 1 << 0,
	HostAccessAllowTransfer   = 1 << 1,
	CreateMapped              = 1 << 2,
	DedicatedMemory           = 1 << 3,
	// CPU reads the memory (e.g. GPU -> CPU readback). Picks cached memory where possible.
	HostAccessRandom          = 1 << 4,
};
using BufferAllocationFlags = Flags<BufferAllocationBits>;
ENUM_BIT_OPERATORS(BufferAllocationBits);

enum class PipelineStageBits : uint64_t
{
	None                      = 0,
	TopOfPipe                 = 1 << 0,
	DrawIndirect              = 1 << 1,
	VertexInput               = 1 << 2,
	VertexShader              = 1 << 3,
	TessellationControlShader = 1 << 4,
	TessellationEvalShader    = 1 << 5,
	GeometryShader            = 1 << 6,
	FragmentShader            = 1 << 7,
	EarlyFragmentTests        = 1 << 8,
	LateFragmentTests         = 1 << 9,
	ColorAttachmentOutput     = 1 << 10,
	ComputeShader             = 1 << 11,
	AllTransfer               = 1 << 12,
	BottomOfPipe              = 1 << 13,
	Host                      = 1 << 14,
	AllGraphics               = 1 << 15,
	AllCommands               = 1 << 16,
};
ENUM_BIT_OPERATORS(PipelineStageBits);
using PipelineStageFlags = Flags<PipelineStageBits>;

enum class AccessBits : uint64_t
{
	None                        = 0,
	IndirectCommandRead         = 1 << 0,
	IndexRead                   = 1 << 1,
	VertexAttributeRead         = 1 << 2,
	UniformRead                 = 1 << 3,
	InputAttachmentRead         = 1 << 4,
	ShaderRead                  = 1 << 5,
	ShaderWrite                 = 1 << 6,
	ColorAttachmentRead         = 1 << 7,
	ColorAttachmentWrite        = 1 << 8,
	DepthStencilAttachmentRead  = 1 << 9,
	DepthStencilAttachmentWrite = 1 << 10,
	TransferRead                = 1 << 11,
	TransferWrite               = 1 << 12,
	HostRead                    = 1 << 13,
	HostWrite                   = 1 << 14,
	MemoryRead                  = 1 << 15,
	MemoryWrite                 = 1 << 16,
	ShaderSampledRead           = 1 << 17,
	ShaderStorageRead           = 1 << 18,
	ShaderStorageWrite          = 1 << 19
};
ENUM_BIT_OPERATORS(AccessBits);
using AccessFlags = Flags<AccessBits>;

enum class ImageAspectBits : uint32_t
{
	None     = 0,
	Color    = 0x00000001,
	Depth    = 0x00000002,
	Stencil  = 0x00000004,
	Metadata = 0x00000008,
	Plane0   = 0x00000010,
	Plane1   = 0x00000020,
	Plane2   = 0x00000040,
};
ENUM_BIT_OPERATORS(ImageAspectBits);
using ImageAspectFlags = Flags<ImageAspectBits>;

enum class ImageUsageFlagBits : uint32_t
{
	Sampled                = 1 << 0,
	ColorAttachment        = 1 << 1,
	DepthStencilAttachment = 1 << 2,
	InputAttachment        = 1 << 3,
	TransferDst            = 1 << 4,
	TransferSrc            = 1 << 5,
	Storage                = 1 << 6,
};
ENUM_BIT_OPERATORS(ImageUsageFlagBits);
using ImageUsageFlags = Flags<ImageUsageFlagBits>;


enum class BindGroupType : uint32_t
{
	UniformBuffer,
	StorageBuffer,
	CombinedImageSampler,
	// Read/write image without a sampler, in General layout. A cube image binds as a 6-layer 2D array.
	StorageImage,
	// Read-only image without a sampler, in ShaderReadOnlyOptimal layout. Pair with a Sampler binding.
	SampledImage,
	// Sampler on its own, set through BindGroupBinding::samplers.
	Sampler,
};

enum class SamplerFilter : uint32_t
{
	Nearest,
	Linear,
};

enum class SamplerMipmapMode : uint32_t
{
	Nearest,
	Linear,
};

enum class SamplerAddressMode : uint32_t
{
	Repeat,
	MirroredRepeat,
	ClampToEdge,
	ClampToBorder,
};

enum class SamplerBorderColor : uint32_t
{
	TransparentBlack,
	OpaqueBlack,
	OpaqueWhite,
};

enum class CompareOp : uint32_t
{
	Never,
	Less,
	Equal,
	LessOrEqual,
	Greater,
	NotEqual,
	GreaterOrEqual,
	Always,
};

enum class ImageType : uint32_t
{
	Image2D,
	// 6 layers (+X, -X, +Y, -Y, +Z, -Z). Sampled as a cube, written as a 6-layer 2D array.
	Cube,
};


enum class ShaderStageFlagBits
{
	None     = 0,
	Vertex   = 1 << 0,
	Fragment = 1 << 1,
	Compute  = 1 << 2,
};
ENUM_BIT_OPERATORS(ShaderStageFlagBits)
using ShaderStageFlags = Flags<ShaderStageFlagBits>;

enum class ImageLayout : uint32_t
{
	Undefined,
	General,
	ColorAttachmentOptimal,
	DepthStencilAttachmentOptimal,
	DepthStencilReadOnlyOptimal,
	ShaderReadOnlyOptimal,
	TransferSrcOptimal,
	TransferDstOptimal,
	Preinitialized,
	DepthAttachmentOptimal,
	DepthReadOnlyOptimal,
	StencilAttachmentOptimal,
	StencilReadOnlyOptimal,
	ReadOnlyOptimal,
	AttachmentOptimal,
	PresentSrc
};

}
