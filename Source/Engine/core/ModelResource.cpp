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
#include "Graphics/FrameResources.h"
#include "Graphics/GpuDevice.h"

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
    if (!m_gpu_state)
    {
        return;
    }

    std::array<gfx::BufferHandle, c_vertex_stream_count> vertex_buffers;
    gfx::BufferHandle index_buffer;
    {
        std::lock_guard lock(m_gpu_state->cs);
        m_gpu_state->is_destroyed = true;
        m_gpu_state->is_ready.store(false, std::memory_order_release);
        for (u32 i = 0; i < c_vertex_stream_count; ++i)
        {
            vertex_buffers[i] = std::move(m_gpu_state->vertex_streams[i].buffer);
        }
        index_buffer = std::move(m_gpu_state->index_buffer);
    }

    if (Graphics::GpuDevice* device = get_gpu_device())
    {
        for (gfx::BufferHandle& vertex_buffer : vertex_buffers)
        {
            if (vertex_buffer)
            {
                device->frame().defer_release(std::move(vertex_buffer));
            }
        }
        if (index_buffer)
        {
            device->frame().defer_release(std::move(index_buffer));
        }
    }
}

bool Model::is_ready() const
{
    return m_gpu_state && m_gpu_state->is_ready.load(std::memory_order_acquire);
}

ModelVertexStream const& Model::get_vertex_stream(ModelVertexStreamType type) const
{
    static ModelVertexStream const s_empty;
    u32 const idx = static_cast<u32>(type);
    ASSERTMSG(idx < c_vertex_stream_count, "Invalid vertex stream.");
    return m_gpu_state ? m_gpu_state->vertex_streams[idx] : s_empty;
}

gfx::BufferHandle const& Model::get_index_buffer() const
{
    static gfx::BufferHandle const s_empty;
    return m_gpu_state ? m_gpu_state->index_buffer : s_empty;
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
        std::vector<ModelVertexPosition> positions_out;
        std::vector<ModelVertexAttributes> attributes_out;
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
            meshlet.first_vertex = positions_out.size();
            meshlet.index_count = static_cast<u64>(mesh->mNumFaces) * 3;
            meshlet.material_index = mesh->mMaterialIndex;
            m_meshes.push_back(meshlet);

            auto positions = mesh->mVertices;
            auto colors = mesh->mColors;
            auto faces = mesh->mFaces;
            auto uv = mesh->mTextureCoords;

            positions_out.reserve(positions_out.size() + mesh->mNumVertices);
            attributes_out.reserve(attributes_out.size() + mesh->mNumVertices);
            indices.reserve(static_cast<std::size_t>(mesh->mNumFaces) * 3);

            constexpr f32 c_scale = 1.0f;
            for (u32 j = 0; j < mesh->mNumVertices; ++j)
            {
                aiVector3D pos = positions[j];
                pos *= transform;

                ModelVertexPosition p{};
                ModelVertexAttributes a{};
                p.position.x = pos.x * c_scale;
                p.position.y = pos.y * c_scale;
                p.position.z = pos.z * c_scale;

                // Update local AABB
                m_aabb.min = hlslpp::min(p.position, m_aabb.min);
                m_aabb.max = hlslpp::max(p.position, m_aabb.max);

                for (u32 k = 0; k < std::min(mesh->GetNumColorChannels(), 4u); ++k)
                {
                    if (mesh->HasVertexColors(i))
                    {
                        a.color[k].x = colors[k][j].r;
                        a.color[k].y = colors[k][j].g;
                        a.color[k].z = colors[k][j].b;
                        a.color[k].w = colors[k][j].a;
                    }
                }

                // Retrieve the UVs
                for (u32 k = 0; k < std::min(mesh->GetNumUVChannels(), 4u); ++k)
                {
                    a.uv[k].x = uv[k][j].x;
                    a.uv[k].y = uv[k][j].y;
                }

                if (mesh->HasNormals())
                {
                    aiVector3D normal = mesh->mNormals[j];
                    normal *= normal_transform;

                    a.normal.x = normal.x;
                    a.normal.y = normal.y;
                    a.normal.z = normal.z;
                }

                if (mesh->HasTangentsAndBitangents())
                {
                    aiVector3D tangent = mesh->mTangents[j];
                    tangent *= normal_transform;

                    aiVector3D bitangent = mesh->mBitangents[j];
                    bitangent *= normal_transform;

                    a.tangent[0].x = tangent.x;
                    a.tangent[0].y = tangent.y;
                    a.tangent[0].z = tangent.z;

                    a.tangent[1].x = bitangent.x;
                    a.tangent[1].y = bitangent.y;
                    a.tangent[1].z = bitangent.z;
                }

                positions_out.push_back(p);
                attributes_out.push_back(a);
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

        ASSERT(positions_out.size() == attributes_out.size());
        m_positions = std::move(positions_out);
        m_attributes = std::move(attributes_out);
        m_indices = std::move(indices);

        if (Graphics::GpuDevice* device = get_gpu_device(); device && !m_positions.empty() && !m_indices.empty())
        {
            m_gpu_state = std::make_shared<GpuState>();

            // Tags are fixed by the vertex structs, so set them up front; only the buffers wait for the upload.
            ModelVertexStream& position_stream = m_gpu_state->vertex_streams[static_cast<u32>(ModelVertexStreamType::Position)];
            position_stream.layout = c_model_position_stream_layout;
            position_stream.stride = sizeof(ModelVertexPosition);
            ModelVertexStream& attribute_stream = m_gpu_state->vertex_streams[static_cast<u32>(ModelVertexStreamType::Attributes)];
            attribute_stream.layout = c_model_attribute_stream_layout;
            attribute_stream.stride = sizeof(ModelVertexAttributes);

            std::string pos_name = path + " - Position Buffer";
            std::string attr_name = path + " - Attribute Buffer";
            std::string ib_name = path + " - Index Buffer";

            device->frame().enqueue_upload([state = m_gpu_state, positions = m_positions, attributes = m_attributes, idxs = m_indices, pos_name = std::move(pos_name), attr_name = std::move(attr_name), ib_name = std::move(ib_name)](Graphics::UploadContext& upload) {
                std::lock_guard lock(state->cs);
                if (state->is_destroyed)
                {
                    return;
                }

                auto create_and_upload = [&upload](ModelVertexStream& stream, std::string const& name, void const* data, u64 vertex_count) {
                    u64 const size = vertex_count * stream.stride;
                    stream.buffer = gfx::RHI::get()->create_buffer(gfx::BufferDesc{
                        .debug_name = name,
                        .size = size,
                        .usage_flags = gfx::BufferUsageBits::VertexBuffer | gfx::BufferUsageBits::TransferDst,
                    });
                    upload.upload_buffer(stream.buffer, 0, data, size);
                };
                create_and_upload(state->vertex_streams[static_cast<u32>(ModelVertexStreamType::Position)], pos_name, positions.data(), positions.size());
                create_and_upload(state->vertex_streams[static_cast<u32>(ModelVertexStreamType::Attributes)], attr_name, attributes.data(), attributes.size());

                state->index_buffer = gfx::RHI::get()->create_buffer(gfx::BufferDesc{
                    .debug_name = ib_name,
                    .size = idxs.size() * sizeof(u32),
                    .usage_flags = gfx::BufferUsageBits::IndexBuffer | gfx::BufferUsageBits::TransferDst,
                });

                upload.upload_buffer(state->index_buffer, 0, idxs.data(), idxs.size() * sizeof(u32));
                state->is_ready.store(true, std::memory_order_release);
            });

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

            auto try_set_texture = [&](aiString const& tex_file, bool srgb, char const* slot_name)
            {
                std::string tex_path = dir_path.string() + "\\" + std::string(tex_file.C_Str());

                TextureInitParameters params{ tex_path, srgb };
                auto texture = ResourceLoader::instance()->load<TextureHandle>(params, true, true);
                u32 const slot = m_materials[j]->get_slot(slot_name);
                if (slot != static_cast<u32>(-1))
                {
                    m_materials[j]->set_texture(slot, texture);
                }
            };

            if (material->GetTexture(AI_MATKEY_BASE_COLOR_TEXTURE, &base_color_texture) == aiReturn_SUCCESS)
            {
                try_set_texture(base_color_texture, true, "Albedo");
            }
            if (material->GetTexture(AI_MATKEY_GLTF_PBRMETALLICROUGHNESS_METALLICROUGHNESS_TEXTURE, &roughness_texture) == aiReturn_SUCCESS)
            {
                try_set_texture(roughness_texture, false, "MetalnessRoughness");
            }

            if (material->GetTexture(aiTextureType_NORMALS, 0, &normal_texture) == aiReturn_SUCCESS)
            {
                try_set_texture(normal_texture, false, "Normal");
            }

            if (material->GetTexture(aiTextureType_AMBIENT_OCCLUSION, 0, &ao_texture) == aiReturn_SUCCESS)
            {
                try_set_texture(ao_texture, false, "AO");
            }

            if (material->GetTexture(aiTextureType_EMISSIVE, 0, &emissive_texture) == aiReturn_SUCCESS)
            {
                try_set_texture(emissive_texture, true, "Emissive");
            }
        }
    }

    for (u32 i = 0; i < m_meshes.size(); ++i)
    {
        aiMesh* mesh = scene->mMeshes[i];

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

        m_vertex_layout_flags.push_back(flags);
    }

    timer.stop();
    LOG_VERBOSE(IO, "Loading model \"{}\" took {} ", path.c_str(), timer.get_time());
    return true;
}
