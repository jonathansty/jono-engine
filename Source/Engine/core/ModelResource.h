#pragma once
#include "ResourceLoader.h"

#include "Graphics/VertexLayout.h"
#include "Math.h"
#include "graphics/ShaderTypes.h"
#include "gfx/rhi.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

class TextureHandle;

using MaterialRef = std::shared_ptr<class MaterialHandle>;
class MaterialInstance;

// The model's vertices are split over two GPU buffers (streams) so depth-only passes (z-prepass, shadows) can bind just
// the positions. Each stream is non-interleaved with the other: vertex i is element i of both buffers.

// Position stream. Must match the position input (location 0) of the shaders.
struct ModelVertexPosition
{
    Shaders::float3 position;
};

// Attribute stream: every other vertex input, interleaved. Must match VS_IN (locations 1+) of the shaders.
struct ModelVertexAttributes
{
    Shaders::float3 normal;

    // Tangents
    Shaders::float3 tangent[4];

    // Colours
    Shaders::float4 color[4];

    // Uvs
    Shaders::float2 uv[4];
};

// The pipeline side (Source/Graphics/PipelineCache.cpp, c_model_position_stride / c_model_attribute_stride and the
// attribute offsets) hard-codes these sizes, because the Graphics module does not include Engine headers.
static_assert(sizeof(ModelVertexPosition) == 12, "Update c_model_position_stride in PipelineCache.cpp");
static_assert(sizeof(ModelVertexAttributes) == 156, "Update c_model_attribute_stride and offsets in PipelineCache.cpp");

enum class ModelVertexStreamType : u8
{
    Position = 0,
    Attributes = 1,
    Count
};

// Attributes each stream can feed. The attribute stream stores every slot (unused ones are zero); which of them hold
// real data for a mesh is Model::get_element_usages.
inline constexpr VertexLayoutFlags c_model_position_stream_layout = VertexLayoutFlags::Position;
inline constexpr VertexLayoutFlags c_model_attribute_stream_layout = static_cast<VertexLayoutFlags>(
    ((static_cast<int>(VertexLayoutFlags::Colour3) << 1) - 1) & ~static_cast<int>(VertexLayoutFlags::Position)); // all flags except Position

// One GPU vertex buffer of a model, tagged with the vertex layout it supports.
struct ModelVertexStream
{
    gfx::BufferHandle buffer;
    VertexLayoutFlags layout = VertexLayoutFlags::None;
    u32 stride = 0; // bytes per vertex
};

struct Mesh
{
    // First vertex offset this mesh starts at in the vertex buffer
    u64 first_vertex = 0;

    // First index location offset this mesh starts at in the index buffer
    u64 first_index = 0;

    // The amount of indices associated with this mesh
    u64 index_count = 0;

    // Index of the material in the model owned material array
    u32 material_index = 0;
};

class Model final
{
public:
    static constexpr u32 c_vertex_stream_count = static_cast<u32>(ModelVertexStreamType::Count);

    Model();

    ~Model();

    bool load(enki::ITaskSet* parent, std::string const& path);

    bool is_ready() const;

    // Only valid once is_ready(). The layout and stride tags are set even before that.
    ModelVertexStream const& get_vertex_stream(ModelVertexStreamType type) const;
    gfx::BufferHandle const& get_index_buffer() const;

    std::vector<Mesh> const& get_meshes() const { return m_meshes; }

    inline MaterialInstance* get_material(u32 idx) const
    {
        ASSERTMSG(idx < static_cast<u32>(m_materials.size()), "Index out of range.");
        return m_materials[idx].get();
    }

    inline VertexLayoutFlags get_element_usages(u32 idx) const
    {
        ASSERTMSG(idx < static_cast<u32>(m_vertex_layout_flags.size()), "Index out of range.");
        return m_vertex_layout_flags[idx];
    }

    u32 get_material_count() const { return static_cast<u32>(m_materials.size()); }

    Math::AABB get_bounding_box() const { return m_aabb; }

private:
    u64 m_index_count = 0;

    // CPU side source data, when changing this it would require a flush to update the gpu buffers
    std::vector<ModelVertexPosition> m_positions;
    std::vector<ModelVertexAttributes> m_attributes;
    std::vector<u32> m_indices;

    std::vector<std::unique_ptr<MaterialInstance>> m_materials;
    std::vector<Mesh> m_meshes;
    std::vector<VertexLayoutFlags> m_vertex_layout_flags;

    Math::AABB m_aabb{};

    // GPU Side data
    struct GpuState
    {
        std::mutex cs;
        std::array<ModelVertexStream, c_vertex_stream_count> vertex_streams{};
        gfx::BufferHandle index_buffer;
        std::atomic<bool> is_ready{ false };
        bool is_destroyed = false;
    };
    std::shared_ptr<GpuState> m_gpu_state;
};

// Render Model resource
class ModelHandle final : public TCachedResource<Model, FromFileResourceParameters>
{
public:
    ModelHandle(FromFileResourceParameters params);

    ~ModelHandle() override;

    bool load(enki::ITaskSet* parent) override;
};