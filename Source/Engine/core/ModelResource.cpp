#include "engine.pch.h"
#include "ModelResource.h"

#include <assimp/GltfMaterial.h>
#include <assimp/Importer.hpp>
#include <assimp/Exporter.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <filesystem>

#include "MaterialResource.h"
#include "TextureResource.h"
#include "Material.h"

#include "GameEngine.h"

const D3D11_INPUT_ELEMENT_DESC ModelVertex::s_input_elements[c_input_element_count] = {
    { "SV_Position", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TANGENT", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 2, DXGI_FORMAT_R32G32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 3, DXGI_FORMAT_R32G32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 }
};

bool ModelHandle::load(enki::ITaskSet* parent)
{
    std::string const& path = get_init_parameters().path;
    m_resource = std::make_shared<Model>();
    if (!m_resource->load(parent, path))
    {
        LOG_ERROR(IO, "Failed to load {}", path);
        return false;
    }

    return true;
}

ModelHandle::ModelHandle(FromFileResourceParameters params)
  : TCachedResource(params)
{
}

ModelHandle::~ModelHandle() = default;

Model::Model() = default;

Model::~Model()
{
    if (get_ri())
    {
        get_ri()->release_resource(m_index_buffer);
        get_ri()->release_resource(m_vertex_buffer);
    }
}

bool Model::load(enki::ITaskSet* parent, std::string const& path)
{
    Timer timer{};
    timer.start();

    std::filesystem::path dir_path = std::filesystem::path(path);
    dir_path = dir_path.parent_path();

    std::string final_path = IO::get()->resolve_path(path);

    // #TODO: Loading vertices breaks due to expecting a specific vertex layout. This is an issue when meshes do not have UVs and can't generate tangents in assimp.
    // The mesh loading pipeline needs to be re-written to allow more flexibility and detecting input layouts per model and pick the most appropriate vertex format (no hardcoded types)

    using namespace Assimp;
    Importer importer = Importer();
    aiScene const* scene = importer.ReadFile(final_path.c_str(), 0);
    scene = importer.ApplyPostProcessing(aiProcess_PreTransformVertices);
    scene = importer.ApplyPostProcessing(aiProcess_Triangulate);
    scene = importer.ApplyPostProcessing(aiProcess_GenNormals);
    scene = importer.ApplyPostProcessing(aiProcess_GenUVCoords);
    scene = importer.ApplyPostProcessing(aiProcess_CalcTangentSpace);
    scene = importer.ApplyPostProcessing(aiProcess_ConvertToLeftHanded | aiProcessPreset_TargetRealtime_Fast);
    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode)
    {
        LOG_ERROR(IO, importer.GetErrorString());
        return false;
    }

    if (scene->HasMeshes())
    {
        std::vector<VertexType> vertices;
        std::vector<u32> indices;
        m_meshes.clear();

        std::map<s32, aiMatrix4x4> transforms;

        // Helper structure to flatten an assimp scene and its transforms
        struct Flattener
        {
            void operator()(aiMatrix4x4 parent, aiNode* node, std::map<s32, aiMatrix4x4>& result)
            {
                aiMatrix4x4 t = node->mTransformation * parent;
                for (u32 i = 0; i < node->mNumMeshes; ++i)
                {
                    result[node->mMeshes[i]] = t;
                }

                for (u32 i = 0; i < node->mNumChildren; ++i)
                {
                    operator()(t, node->mChildren[i], result);
                }
            }
        };

        aiNode* root = scene->mRootNode;
        Flattener fn{};
        fn(aiMatrix4x4(), root, transforms);

        m_aabb.min = (float3)(std::numeric_limits<f32>::max());
        m_aabb.max = (float3)(-std::numeric_limits<f32>::max());
        for (u32 i = 0; i < scene->mNumMeshes; ++i)
        {
            aiMesh const* mesh = scene->mMeshes[i];
            ASSERT(mesh->HasPositions() && mesh->HasNormals());

            aiMatrix4x4 const& transform = transforms[i];

            aiMatrix3x3 normal_transform = aiMatrix3x3{
                transform.a1, transform.a2, transform.a3,
                transform.b1, transform.b2, transform.b3,
                transform.c1, transform.c2, transform.c3
            };

            Mesh meshlet{};
            meshlet.first_index = indices.size();
            meshlet.first_vertex = vertices.size();
            meshlet.index_count = static_cast<u64>(mesh->mNumFaces) * 3;
            meshlet.material_index = mesh->mMaterialIndex;
            m_meshes.push_back(meshlet);

            auto positions = mesh->mVertices;
            auto colors = mesh->mColors;
            auto faces = mesh->mFaces;
            auto uv = mesh->mTextureCoords;

            vertices.reserve(mesh->mNumVertices);
            indices.reserve(static_cast<std::size_t>(mesh->mNumFaces) * 3);

            constexpr f32 c_scale = 1.0f;
            for (u32 j = 0; j < mesh->mNumVertices; ++j)
            {
                aiVector3D pos = positions[j];
                pos *= transform;

                VertexType v{};
                v.position.x = pos.x * c_scale;
                v.position.y = pos.y * c_scale;
                v.position.z = pos.z * c_scale;

                // Update local AABB
                m_aabb.min = hlslpp::min(v.position, m_aabb.min);
                m_aabb.max = hlslpp::max(v.position, m_aabb.max);

                for (u32 k = 0; k < std::min(mesh->GetNumColorChannels(), 4u); ++k)
                {
                    if (mesh->HasVertexColors(i))
                    {
                        v.color[k].x = colors[k][j].r;
                        v.color[k].y = colors[k][j].g;
                        v.color[k].z = colors[k][j].b;
                        v.color[k].w = colors[k][j].a;
                    }
                }

                // Retrieve the UVs
                for (u32 k = 0; k < std::min(mesh->GetNumUVChannels(), 4u); ++k)
                {
                    v.uv[k].x = uv[k][j].x;
                    v.uv[k].y = uv[k][j].y;
                }

                if (mesh->HasNormals())
                {
                    aiVector3D normal = mesh->mNormals[j];
                    normal *= normal_transform;

                    v.normal.x = normal.x;
                    v.normal.y = normal.y;
                    v.normal.z = normal.z;
                }

                if (mesh->HasTangentsAndBitangents())
                {
                    aiVector3D tangent = mesh->mTangents[j];
                    tangent *= normal_transform;

                    aiVector3D bitangent = mesh->mBitangents[j];
                    bitangent *= normal_transform;

                    v.tangent[0].x = tangent.x;
                    v.tangent[0].y = tangent.y;
                    v.tangent[0].z = tangent.z;

                    v.tangent[1].x = bitangent.x;
                    v.tangent[1].y = bitangent.y;
                    v.tangent[1].z = bitangent.z;
                }

                vertices.push_back(v);
            }

            for (u32 k = 0; k < mesh->mNumFaces; ++k)
            {
                aiFace const& f = faces[k];
                for (u32 idx = 0; idx < f.mNumIndices; ++idx)
                {
                    indices.push_back(f.mIndices[idx]);
                }
            }
        }

        m_vertices = std::move(vertices);
        m_indices = std::move(indices);

        // Create our buffers
        BufferDesc buffer_desc{};
        SubresourceData data{};

        buffer_desc.ByteWidth = UINT(m_vertices.size() * sizeof(m_vertices[0]));
        buffer_desc.StructureByteStride = UINT(sizeof(m_vertices[0]));
        buffer_desc.Usage = D3D11_USAGE_IMMUTABLE;
        buffer_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        buffer_desc.CPUAccessFlags = 0;

        data.pSysMem = m_vertices.data();

        if (get_ri())
        {
            std::string vertex_buf_name = path + " - Vertex Buffer";
            m_vertex_buffer = get_ri()->create_buffer(buffer_desc, &data, vertex_buf_name);
            ASSERT(m_vertex_buffer.is_valid());

            buffer_desc.ByteWidth = UINT(m_indices.size() * sizeof(m_indices[0]));
            buffer_desc.StructureByteStride = sizeof(m_indices[0]);
            buffer_desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
            data.pSysMem = m_indices.data();

            std::string index_buf_name = path + " - Index Buffer";
            m_index_buffer = get_ri()->create_buffer(buffer_desc, &data, index_buf_name);
            ASSERT(m_index_buffer.is_valid());
            m_index_count = m_indices.size();
        }
    }

    if (scene->HasMaterials())
    {
        MaterialInitParameters parameters{};
        parameters.load_type = MaterialInitParameters::LoadType::FromFile;
        parameters.name = IO::get()->resolve_path("res:/Engine/default.material");

        // #TODO: Data-drive from the model meta information or somehow pick the right defines for our material based on what the model provides
        if (strstr(path.c_str(), "Box.gltf"))
        {
            parameters.name = IO::get()->resolve_path("res:/Engine/untextured.material");
        }

        std::shared_ptr<MaterialHandle> base_material = ResourceLoader::instance()->load<MaterialHandle>(parameters, false, true);

        if (!base_material)
        {
            LOG_WARNING(IO, "Failed to load mesh material");
            base_material = std::make_shared<MaterialHandle>(parameters);
        }

        // Resize our materials and textures
        m_materials.resize(scene->mNumMaterials);
        for (u32 j = 0; j < m_materials.size(); ++j)
        {
            aiMaterial* material = scene->mMaterials[j];

            bool double_sided = false;
            if (material->Get(AI_MATKEY_TWOSIDED, double_sided) == aiReturn_SUCCESS)
            {
                parameters.double_sided = double_sided;
            }

            m_materials[j] = std::make_unique<MaterialInstance>(base_material);

            // Load the required textures from the assimp imported file
            aiString base_color_texture;
            aiString roughness_texture;
            aiString normal_texture;
            aiString ao_texture;
            aiString emissive_texture;

            if (material->GetTexture(AI_MATKEY_BASE_COLOR_TEXTURE, &base_color_texture) == aiReturn_SUCCESS)
            {
                std::string tex_path = dir_path.string() + "\\" + std::string(base_color_texture.C_Str());

                TextureInitParameters params{ tex_path, true };
                auto texture = ResourceLoader::instance()->load<TextureHandle>(params, true, true);
                u32 slot = m_materials[j]->get_slot("Albedo");
                m_materials[j]->set_texture(slot, texture);
            }
            if (material->GetTexture(AI_MATKEY_GLTF_PBRMETALLICROUGHNESS_METALLICROUGHNESS_TEXTURE, &roughness_texture) == aiReturn_SUCCESS)
            {
                std::string tex_path = dir_path.string() + "\\" + std::string(roughness_texture.C_Str());

                TextureInitParameters params{ tex_path, false };
                auto texture = ResourceLoader::instance()->load<TextureHandle>(params, true, true);
                u32 slot = m_materials[j]->get_slot("MetalnessRoughness");
                m_materials[j]->set_texture(slot, texture);
            }

            if (material->GetTexture(aiTextureType_NORMALS, 0, &normal_texture) == aiReturn_SUCCESS)
            {
                std::string tex_path = dir_path.string() + "\\" + std::string(normal_texture.C_Str());

                TextureInitParameters params{ tex_path, false };
                auto texture = ResourceLoader::instance()->load<TextureHandle>(params, true, true);
                u32 slot = m_materials[j]->get_slot("Normal");
                m_materials[j]->set_texture(slot, texture);
            }

            if (material->GetTexture(aiTextureType_AMBIENT_OCCLUSION, 0, &ao_texture) == aiReturn_SUCCESS)
            {
                std::string tex_path = dir_path.string() + "\\" + std::string(ao_texture.C_Str());

                TextureInitParameters params{ tex_path, false };
                auto texture = ResourceLoader::instance()->load<TextureHandle>(params, true, true);
                u32 slot = m_materials[j]->get_slot("AO");
                m_materials[j]->set_texture(slot, texture);
            }

            if (material->GetTexture(aiTextureType_EMISSIVE, 0, &emissive_texture) == aiReturn_SUCCESS)
            {
                std::string tex_path = dir_path.string() + "\\" + std::string(emissive_texture.C_Str());

                TextureInitParameters params{ tex_path, true };
                auto texture = ResourceLoader::instance()->load<TextureHandle>(params, true, true);
                u32 slot = m_materials[j]->get_slot("Emissive");
                m_materials[j]->set_texture(slot, texture);
            }
        }
    }

    for (u32 i = 0; i < m_meshes.size(); ++i)
    {
        // #TODO: Create input layouts based on the mesh information
        // #TODO: Store input layout information for the shader (for compatibility)
        aiMesh* mesh = scene->mMeshes[i];

        u32 mat_idx = m_meshes[i].material_index;
        MaterialInstance const* material = m_materials[mat_idx].get();
        Graphics::Shader const* shader = material->get_vertex_shader().get();

        // Construct the vertex layout flags to track compatibility with material/shaders
        VertexLayoutFlags flags = (VertexLayoutFlags)0;
        ASSERT(mesh->HasPositions() && mesh->HasNormals());
        flags |= VertexLayoutFlags::Position;
        flags |= VertexLayoutFlags::Normal;

        for (u32 j = 0; j < mesh->GetNumUVChannels(); ++j)
        {
            if (mesh->HasTextureCoords(j))
            {
                flags |= (VertexLayoutFlags::UV0 << j);
            }

            if (mesh->HasTangentsAndBitangents())
            {
                flags |= (VertexLayoutFlags::Tangent0 << (j * 2));
                flags |= (VertexLayoutFlags::Tangent0 << (j * 2 + 1));
            }
        }

        for (u32 j = 0; j < mesh->GetNumColorChannels(); ++j)
        {
            if (mesh->HasVertexColors(j))
            {
                flags |= (VertexLayoutFlags::Colour0 << j);
            }
        }

        // Build the input layout based on the ModelVertex and exclude anything that our mesh is not providing. This allows us to render meshes with error shaders.
        std::vector<D3D11_INPUT_ELEMENT_DESC> desc;
        desc.reserve(9);

        UINT offset = 0;
        if (any(flags & VertexLayoutFlags::Position))
        {
            desc.push_back({ "SV_Position", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offset, D3D11_INPUT_PER_VERTEX_DATA, 0 });
        }
        offset += sizeof(Shaders::float3);

        if (any(flags & VertexLayoutFlags::Normal))
        {
            desc.push_back({ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offset, D3D11_INPUT_PER_VERTEX_DATA, 0 });
        }
        offset += sizeof(Shaders::float3);

        for (u32 t = 0; t < 4; ++t)
        {
            if (any(flags & (VertexLayoutFlags::Tangent0 << t)))
            {
                desc.push_back({ "TANGENT", t, DXGI_FORMAT_R32G32B32_FLOAT, 0, offset, D3D11_INPUT_PER_VERTEX_DATA, 0 });
            }
            offset += sizeof(Shaders::float3);
        }

        for (u32 t = 0; t < 4; ++t)
        {
            if (any(flags & (VertexLayoutFlags::Colour0 << t)))
            {
                desc.push_back({ "COLOR", t, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offset, D3D11_INPUT_PER_VERTEX_DATA, 0 });
            }
            offset += sizeof(Shaders::float4);
        }

        for (u32 t = 0; t < 4; ++t)
        {
            if (any(flags & (VertexLayoutFlags::UV0 << t)))
            {
                desc.push_back({ "TEXCOORD", t, DXGI_FORMAT_R32G32_FLOAT, 0, offset, D3D11_INPUT_PER_VERTEX_DATA, 0 });
            }
            offset += sizeof(Shaders::float2);
        }

        m_vertex_layout_flags.push_back(flags);
        if (get_ri())
        {
            auto il = get_ri()->create_input_layout(desc, shader->get_byte_code(), static_cast<u32>(shader->get_byte_code_length()));
            m_vertex_layouts.push_back(il);
        }
    }

    timer.stop();
    LOG_VERBOSE(IO, "Loading model \"{}\" took {} ", path.c_str(), timer.get_time());
    return true;
}
