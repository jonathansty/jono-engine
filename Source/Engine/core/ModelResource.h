#pragma once
#include "ResourceLoader.h"

#include "Graphics/VertexLayout.h"
#include "Math.h"
#include "graphics/ShaderTypes.h"
#include "gfx/rhi.h"

#include <atomic>
#include <memory>
#include <mutex>

class TextureHandle;

using MaterialRef = std::shared_ptr<class MaterialHandle>;
class MaterialInstance;

// This needs to match VS_IN for the shaders we are trying to use
struct ModelVertex
{
    Shaders::float3 position;
    Shaders::float3 normal;

    // Tangents
    Shaders::float3 tangent[4];

    // Colours
    Shaders::float4 color[4];

    // Uvs
    Shaders::float2 uv[4];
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
    using VertexType = ModelVertex;

    Model();

    ~Model();

    bool load(enki::ITaskSet* parent, std::string const& path);

    bool is_ready() const;

    gfx::BufferHandle const& get_vertex_buffer() const;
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
    std::vector<VertexType> m_vertices;
    std::vector<u32> m_indices;

    std::vector<std::unique_ptr<MaterialInstance>> m_materials;
    std::vector<Mesh> m_meshes;
    std::vector<VertexLayoutFlags> m_vertex_layout_flags;

    Math::AABB m_aabb{};

    // GPU Side data
    struct GpuState
    {
        std::mutex cs;
        gfx::BufferHandle vertex_buffer;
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