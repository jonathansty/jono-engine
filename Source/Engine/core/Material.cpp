#include "engine.pch.h"
#include "Material.h"
#include "GameEngine.h"
#include "MaterialResource.h"
#include "ModelResource.h"
#include "TextureResource.h"

#include "shaders/CommonShared.h"
#include "Graphics/GpuDevice.h"
#include "Graphics/RenderContext.h"
#include "Graphics/ShaderStage.h"
#include "graphics/Graphics.h"
#include "graphics/Renderer.h"
#include "graphics/Shader.h"
#include "graphics/ShaderCache.h"

#include "Parsing/Yaml.h"

#include <algorithm>
#include <cstring>

namespace
{

void apply_material_state(
    IMaterialObject const& mat,
    Graphics::RenderContext& ctx,
    Graphics::PipelineKey& out_key,
    VertexLayoutFlags mesh_flags,
    Graphics::ViewParams const& params)
{
    out_key.raster = mat.is_double_sided() ? Graphics::RasterPreset::CullNone : Graphics::RasterPreset::CullBack;

    Graphics::ShaderConstRef vertex_shader =  mat.get_vertex_shader();
    bool depth_pass = is_depth_pass(params.pass);
    if (depth_pass)
    {
        vertex_shader = mat.get_depth_only_shader();
    }

    Graphics::ShaderConstRef pixel_shader = mat.get_pixel_shader();
    Graphics::ShaderConstRef debug_shader = mat.get_debug_pixel_shader();

    if (!vertex_shader || !vertex_shader->is_valid())
    {
        vertex_shader = Graphics::get_error_shader_vx();
    }

    if (!pixel_shader || !pixel_shader->is_valid())
    {
        pixel_shader = Graphics::get_error_shader_px();
    }

    if (!debug_shader || !debug_shader->is_valid())
    {
        debug_shader = Graphics::get_error_shader_px();
    }

    if (vertex_shader && !is_vertex_layout_compatible(mesh_flags, vertex_shader->get_usage_flags()))
    {
        vertex_shader = Graphics::get_error_shader_vx();
        pixel_shader = Graphics::get_error_shader_px();
        debug_shader = Graphics::get_error_shader_px();
    }

    out_key.vs = vertex_shader ? vertex_shader->get_handle() : gfx::ShaderHandle{};
    // The pipeline declares exactly the inputs the vertex shader reads (reflected from SPIR-V), not everything the
    // mesh has. The compatibility check above guarantees the mesh provides all of them.
    out_key.vertex_layout = vertex_shader ? vertex_shader->get_usage_flags() : VertexLayoutFlags::None;

    if (params.pass == Graphics::RenderPass::Opaque)
    {
        Graphics::ShaderConstRef active_ps = (params.debug_mode != 0) ? debug_shader : pixel_shader;
        out_key.ps = active_ps ? active_ps->get_handle() : gfx::ShaderHandle{};

        std::vector<gfx::ImageHandle> images;
        mat.get_texture_images(images);

        ASSERTMSG(images.size() <= Texture_MaterialSlotEnd, "Currently we do not support more than 5 textures per material.");
        for (std::size_t i = 0; i < images.size(); ++i)
        {
            ctx.bindings.srv(Texture_MaterialSlotStart + static_cast<u32>(i), images[i]);
        }

        ctx.bindings.cb(Buffer_Material, mat.get_cb_allocation());
    }
    else
    {
        out_key.ps = {};
    }
}

} // namespace

PersistentUniformBuffer::~PersistentUniformBuffer()
{
    release();
}

PersistentUniformBuffer& PersistentUniformBuffer::operator=(PersistentUniformBuffer&& rhs) noexcept
{
    if (this != &rhs)
    {
        release();
        m_state = std::move(rhs.m_state);
    }
    return *this;
}

void PersistentUniformBuffer::release()
{
    if (!m_state)
    {
        return;
    }

    gfx::BufferHandle buffer;
    {
        std::lock_guard lock(m_state->cs);
        m_state->is_destroyed = true;
        m_state->is_ready.store(false, std::memory_order_release);
        buffer = std::move(m_state->buffer);
    }

    if (buffer)
    {
        if (Graphics::GpuDevice* device = get_gpu_device())
        {
            device->frame().defer_release(std::move(buffer));
        }
    }

    m_state.reset();
}

void PersistentUniformBuffer::upload(void const* data, u64 size_bytes, std::string debug_name)
{
    if (size_bytes == 0)
    {
        return;
    }

    u64 const padded_size = ((size_bytes + 15) / 16) * 16;
    std::vector<u8> bytes(padded_size, 0);
    if (data)
    {
        std::memcpy(bytes.data(), data, size_bytes);
    }

    if (!m_state)
    {
        m_state = std::make_shared<State>();
    }

    if (Graphics::GpuDevice* device = get_gpu_device())
    {
        device->frame().enqueue_upload([state = m_state, bytes = std::move(bytes), padded_size, name = std::move(debug_name)](Graphics::UploadContext& upload) {
            std::lock_guard lock(state->cs);
            if (state->is_destroyed)
            {
                return;
            }

            if (!state->buffer || state->size != padded_size)
            {
                if (state->buffer)
                {
                    upload.frame.defer_release(std::move(state->buffer));
                }

                state->buffer = gfx::RHI::get()->create_buffer(gfx::BufferDesc{
                    .debug_name = name,
                    .size = padded_size,
                    .usage_flags = gfx::BufferUsageBits::UniformBuffer | gfx::BufferUsageBits::TransferDst,
                });
                state->size = padded_size;
            }

            upload.upload_buffer(state->buffer, 0, bytes.data(), bytes.size());
            state->is_ready.store(true, std::memory_order_release);
        });
    }
}

Graphics::ConstantAllocation PersistentUniformBuffer::as_allocation() const
{
    if (m_state && m_state->is_ready.load(std::memory_order_acquire))
    {
        return Graphics::ConstantAllocation{ m_state->buffer, 0, m_state->size, nullptr };
    }

    return {};
}

Material::Material()
  : m_double_sided(false)
  , m_vertex_shader()
  , m_pixel_shader()
  , m_debug_pixel_shader()
  , m_textures()
{
}

std::unique_ptr<Material> Material::create(Graphics::ShaderRef const& vertex_shader, Graphics::ShaderRef const& pixel_shader, u32 initial_data_size, void* initial_data)
{
    auto obj = std::make_unique<Material>();
    obj->m_vertex_shader = vertex_shader;
    obj->m_pixel_shader = pixel_shader;

    // For now each material has its own constant buffer
    if (initial_data_size > 0)
    {
        obj->m_material_cb.upload(initial_data, initial_data_size, "Material CB");
    }

    return obj;
}

std::unique_ptr<Material> Material::load(std::string const& path)
{
    IO::IFileRef file = IO::get()->open_file(path.c_str(), IO::Mode::Read, false);
    if (file)
    {
        Yaml::Document doc = Yaml::Document(path.c_str());
        Yaml::Node root = doc.get_root();

        if (doc.is_valid())
        {
            using namespace Graphics;

            Yaml::Node info_node = root["info"];
            std::string name = info_node["name"].As<std::string>();

            Yaml::Node shaders_node = root["shaders"];
            std::string pixel_path = shaders_node["opaque"].As<std::string>();
            std::string debug_pixel_path = shaders_node["debug"].As<std::string>();
            std::string vertex_shader_path = shaders_node["vertex"].As<std::string>();
            bool double_sided = info_node["double_sided"].As<bool>();

            ShaderCompiler::CompileParameters params{};
            params.entry_point = "main";

            Yaml::Node im = root["defines"];
            if (im.Size())
            {
                for (auto it = im.Begin(); it != im.End(); it++)
                {
                    std::string define = (*it).second["id"].As<std::string>();
                    std::string value = (*it).second["value"].As<std::string>();
                    params.defines.push_back({ define, value });
                }
            }
            params.flags = ShaderCompiler::CompilerFlags::CompileDebug;
            params.stage = ShaderStage::Pixel;

            // Get pixel shader
            ShaderCreateParams create_params{};
            create_params.params = params;
            create_params.path = IO::get()->resolve_path(pixel_path);
            auto pixel_shader = ShaderCache::instance()->find_or_create(create_params);

            create_params.params = params;
            create_params.path = IO::get()->resolve_path(debug_pixel_path);
            auto debug_shader = ShaderCache::instance()->find_or_create(create_params);

            create_params.params.stage = ShaderStage::Vertex;
            create_params.path = IO::get()->resolve_path(vertex_shader_path);
            auto vertex_shader = ShaderCache::instance()->find_or_create(create_params);

            create_params.params.stage = ShaderStage::Vertex;
            create_params.path = IO::get()->resolve_path(vertex_shader_path);
            create_params.params.defines.push_back({ "DEPTH_ONLY", "1" });
            auto depth_only_vertex_shader = ShaderCache::instance()->find_or_create(create_params);

            if (!pixel_shader)
            {
                pixel_shader = Graphics::get_error_shader_px();
                LOG_ERROR(Graphics, "Failed to find base pixel shader. Using error shader.");
            }

            if (!depth_only_vertex_shader)
            {
                depth_only_vertex_shader = Graphics::get_error_shader_vx();
                LOG_ERROR(Graphics, "Failed to find base vertex shader. Using error shader.");
            }

            if (!vertex_shader)
            {
                vertex_shader = Graphics::get_error_shader_vx();
                LOG_ERROR(Graphics, "Failed to find base vertex shader. Using error shader.");
            }

            if (!debug_shader)
            {
                debug_shader = Graphics::get_error_shader_px();
                LOG_ERROR(Graphics, "Failed to find base debug shader. Using error shader.");
            }

            std::unique_ptr<Material> result = std::make_unique<Material>();
            result->m_double_sided = double_sided;
            result->m_vertex_shader = vertex_shader;
            result->m_pixel_shader = pixel_shader;
            result->m_debug_pixel_shader = debug_shader;
            result->m_depth_only_vs = depth_only_vertex_shader;

            u32 param_data_byte_size = 0;
            if (!root["parameters"].IsNone())
            {
                for (auto it = root["parameters"].Begin(); it != root["parameters"].End(); it++)
                {
                    // Offset in floats
                    u32 offset = (*it).second["offset"].As<u32>();
                    std::string parameter_name = (*it).second["id"].As<std::string>();
                    Identifier64 param_hash = Identifier64(parameter_name);
                    std::string parameter_type = (*it).second["type"].As<std::string>();
                    std::string parameter_value = (*it).second["value"].As<std::string>();

                    static std::unordered_map<Identifier64, std::size_t> s_type_sizes = {
                        { Identifier64("float"), sizeof(f32) },
                        { Identifier64("float2"), 2 * sizeof(f32) },
                        { Identifier64("float3"), 3 * sizeof(f32) },
                        { Identifier64("float4"), 4 * sizeof(f32) },
                        { Identifier64("int"), sizeof(s32) }
                    };

                    ParameterInfo info{};
                    info.offset = offset; // Convert to offset in bytes

                    u32 byte_size = static_cast<u32>(s_type_sizes[Identifier64(parameter_type)]);
                    info.size = byte_size;

                    param_data_byte_size += byte_size;
                    param_data_byte_size = std::max<u32>(param_data_byte_size, static_cast<u32>(offset * sizeof(f32)) + byte_size);
                    result->m_param_data.resize(param_data_byte_size);

                    f32* data = reinterpret_cast<f32*>(result->m_param_data.data());

                    if (parameter_type == "float3" || parameter_type == "float4")
                    {
                        f32 values[4] = {};

                        u32 i = 0;
                        while (parameter_value.find(',') != std::string::npos)
                        {
                            std::size_t pos = parameter_value.find(',');
                            std::string value = parameter_value.substr(0, pos);
                            values[i++] = std::stof(value.c_str());

                            parameter_value = parameter_value.substr(pos + 1);
                        }

                        if (!parameter_value.empty())
                        {
                            values[i++] = std::stof(parameter_value.c_str());
                        }

                        for (u32 j = 0; j < i; ++j)
                        {
                            data[offset + j] = values[j];
                        }
                    }
                    else if (parameter_type == "float")
                    {
                        f32 value = std::stof(parameter_value);
                        data[offset] = value;
                    }
                    else
                    {
                        FAILMSG("Type unsupported!");
                    }

                    result->m_parameters[param_hash] = info;
                }
                result->m_material_cb.upload(result->m_param_data.data(), result->m_param_data.size(), name + " CB");
            }

            for (auto it = root["textures"].Begin(); it != root["textures"].End(); it++)
            {
                Yaml::Node n = (*it).second;
                std::string texture_path = n["path"].As<std::string>();
                std::string texture_id = n["id"].As<std::string>();
                u32 slot = n["slot"].As<u32>();

                result->m_textures.resize(slot + 1);
                result->m_texture_slot_mapping[Identifier64(texture_id.data())] = slot;

                if (texture_path[0] == '*')
                {
                    if (texture_path == "*White")
                    {
                        result->m_textures[slot] = TextureHandle::white();
                    }
                    else if (texture_path == "*Black")
                    {
                        result->m_textures[slot] = TextureHandle::black();
                    }
                    else if (texture_path == "*Normal")
                    {
                        result->m_textures[slot] = TextureHandle::default_normal();
                    }
                    else if (texture_path == "*MetalnessRoughness")
                    {
                        result->m_textures[slot] = TextureHandle::default_roughness();
                    }
                }
                else
                {
                    TextureHandle::init_parameters load_params{};
                    load_params.path = texture_path;
                    load_params.srgb = (texture_id == "Albedo" || texture_id == "Emissive");
                    auto handle = *ResourceLoader::instance()->load<TextureHandle>(load_params, true, true);
                    result->m_textures[slot] = handle;
                }
            }

            return result;
        }

        return {};
    }

    return {};
}

void Material::get_texture_images(std::vector<gfx::ImageHandle>& images) const
{
    for (std::size_t i = 0; i < m_textures.size(); ++i)
    {
        if (m_textures[i])
        {
            Texture const* texture = *m_textures[i];
            images.push_back(texture && texture->is_ready() ? texture->get_image() : gfx::ImageHandle{});
        }
        else
        {
            images.push_back(gfx::ImageHandle{});
        }
    }
}

u32 Material::get_texture_count() const
{
    return static_cast<u32>(m_textures.size());
}

std::vector<u8> const& Material::get_param_data() const
{
    return m_param_data;
}

ParameterInfo const* Material::find_parameter(Identifier64 const& id) const
{
    if (auto it = m_parameters.find(id); it != m_parameters.end())
    {
        return &it->second;
    }
    return nullptr;
}

void Material::apply(Graphics::RenderContext& ctx, Graphics::PipelineKey& out_key, VertexLayoutFlags mesh_flags, Graphics::ViewParams const& params) const
{
    apply_material_state(*this, ctx, out_key, mesh_flags, params);
}

MaterialInstance::MaterialInstance(std::shared_ptr<MaterialHandle const> const& base_material)
  : m_resource(base_material)
{
    // Construct a copy of the original buffer + overrides
    IMaterialObject const* obj = get_material_obj();
    m_textures.resize(obj->get_texture_count());
}

MaterialInstance::MaterialInstance() = default;

MaterialInstance::~MaterialInstance() = default;

void MaterialInstance::bind(IMaterialObject const* obj)
{
    m_obj = obj;
    m_material_data = obj->get_param_data();
}

void MaterialInstance::apply(Graphics::RenderContext& ctx, Graphics::PipelineKey& out_key, VertexLayoutFlags mesh_flags, Graphics::ViewParams const& params) const
{
    apply_material_state(*this, ctx, out_key, mesh_flags, params);
}

u32 MaterialInstance::get_slot(Identifier64 const& slot_id) const
{
    return get_material_obj()->get_slot(slot_id);
}

void MaterialInstance::set_texture(Identifier64 const& slot_id, std::shared_ptr<TextureHandle> const& tex)
{
    u32 const slot = get_slot(slot_id);
    if (slot < m_textures.size())
    {
        m_textures[slot] = tex;
        m_needs_flush = true;
    }
}

void MaterialInstance::set_texture(u32 slot, std::shared_ptr<TextureHandle> const& resource)
{
    if (slot < m_textures.size())
    {
        m_textures[slot] = resource;
        m_needs_flush = true;
    }
}

void MaterialInstance::set_param_float(Identifier64 const& parameter_id, f32 value)
{
    FloatParameter param = FloatParameter{
        parameter_id,
        value
    };
    m_float_parameters.push_back(param);
    m_needs_flush = true;
    // Without this, update() never creates the instance constant buffer and the override has no effect
    m_has_overridden_parameters = true;
}

void MaterialInstance::set_param_float3(Identifier64 const& parameter_id, float3 value)
{
    Float3Parameter param = Float3Parameter{
        parameter_id,
        value
    };
    m_float3_parameters.push_back(param);
    m_needs_flush = true;
    m_has_overridden_parameters = true;
}

void MaterialInstance::update()
{
    if (m_needs_flush)
    {
        IMaterialObject const* obj = get_material_obj();

        // Apply all the float parameters
        f32* data = reinterpret_cast<f32*>(m_material_data.data());
        for (FloatParameter const& param : m_float_parameters)
        {
            ParameterInfo const* info = obj->find_parameter(param.hash);
            data[info->offset] = param.value;
        }
        m_float_parameters.clear();

        for (Float3Parameter const& param : m_float3_parameters)
        {
            ParameterInfo const* info = obj->find_parameter(param.hash);
            data[info->offset + 0] = param.value.x;
            data[info->offset + 1] = param.value.y;
            data[info->offset + 2] = param.value.z;
        }
        m_float3_parameters.clear();

        if (m_has_overridden_parameters)
        {
            // update the parameter data
            m_instance_cb.upload(m_material_data.data(), m_material_data.size(), "MaterialInstance CB");
        }

        m_needs_flush = false;
    }
}

void MaterialInstance::get_texture_images(std::vector<gfx::ImageHandle>& images) const
{
    // Get the base images
    get_material_obj()->get_texture_images(images);

    // Now apply the instance's overrides
    for (std::size_t i = 0; i < m_textures.size() && i < images.size(); ++i)
    {
        if (m_textures[i])
        {
            Texture const* texture = m_textures[i]->get();
            images[i] = texture && texture->is_ready() ? texture->get_image() : gfx::ImageHandle{};
        }
    }
}

Graphics::ConstantAllocation MaterialInstance::get_cb_allocation() const
{
    if (m_instance_cb.is_valid())
    {
        return m_instance_cb.as_allocation();
    }

    return get_material_obj()->get_cb_allocation();
}

Material const* MaterialInstance::get_material() const
{
    MaterialHandle const* res = m_resource.get();
    return res->get();
}

bool MaterialInstance::is_double_sided() const
{
    return get_material_obj()->is_double_sided();
}

IMaterialObject const* MaterialInstance::get_material_obj() const
{
    return m_obj ? m_obj : m_resource->get();
}

u32 MaterialInstance::get_texture_count() const
{
    return get_material_obj()->get_texture_count();
}

std::vector<u8> const& MaterialInstance::get_param_data() const
{
    return get_material_obj()->get_param_data();
}

ParameterInfo const* MaterialInstance::find_parameter(Identifier64 const& id) const
{
    return get_material_obj()->find_parameter(id);
}
