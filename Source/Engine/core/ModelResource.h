#pragma once
#include "ResourceLoader.h"

#include "Graphics/GraphicsResourceHandle.h"
#include "Graphics/VertexLayout.h"
#include "Math.h"
#include "graphics/ShaderTypes.h"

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

    static constexpr std::size_t c_input_element_count = 9;
    static const D3D11_INPUT_ELEMENT_DESC s_input_elements[c_input_element_count];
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

struct InputLayout
{
    VertexLayoutFlags usages{};
    GraphicsResourceHandle resource;
};

class Model final
{
public:
    using VertexType = ModelVertex;

    Model();

    ~Model();

    bool load(enki::ITaskSet* parent, std::string const& path);

    GraphicsResourceHandle get_vertex_buffer() const { return m_vertex_buffer; }
    GraphicsResourceHandle get_index_buffer() const { return m_index_buffer; }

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
    inline GraphicsResourceHandle get_vertex_layout(u32 idx) const
    {
        return m_vertex_layouts[idx];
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
    std::vector<GraphicsResourceHandle> m_vertex_layouts;

    Math::AABB m_aabb{};

    // GPU Side data
    GraphicsResourceHandle m_vertex_buffer;
    GraphicsResourceHandle m_index_buffer;
};

// Render Model resource
class ModelHandle final : public TCachedResource<Model, FromFileResourceParameters>
{
public:
    ModelHandle(FromFileResourceParameters params);

    ~ModelHandle() override;

    bool load(enki::ITaskSet* parent) override;
};