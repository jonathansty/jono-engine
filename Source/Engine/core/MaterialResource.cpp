#include "engine.pch.h"
#include "MaterialResource.h"

#include "GameEngine.h"
#include "Material.h"
#include "ModelResource.h"
#include "TextureResource.h"

#include "graphics/ShaderCache.h"
#include "graphics/ShaderCompiler.h"

bool MaterialHandle::load(enki::ITaskSet* parent)
{
    using namespace Graphics;

    if (get_init_parameters().load_type == MaterialInitParameters::LoadType::FromFile)
    {
        m_resource = Material::load(get_init_parameters().name);
    }
    else
    {
        ShaderCompiler::CompileParameters params{};
        params.entry_point = "main";
        params.defines.push_back({ "LIGHTING_MODEL", "LIGHTING_MODEL_PBR" });
        params.flags = ShaderCompiler::CompilerFlags::CompileDebug;
        params.stage = ShaderStage::Pixel;

        // Get pixel shader
        ShaderCreateParams create_params{};
        create_params.params = params;
        create_params.path = "Source/Engine/shaders/DefaultGGX_Opaque.px.slang";
        auto pixel_shader = ShaderCache::instance()->find_or_create(create_params);

        // Get debug pixel shader
        create_params.params = params;
        create_params.path = "Source/Engine/shaders/DefaultGGX_Debug.px.slang";
        auto debug_shader = ShaderCache::instance()->find_or_create(create_params);

        create_params.params.stage = ShaderStage::Vertex;
        create_params.path = "Source/Engine/shaders/DefaultVertex.vx.slang";
        auto vertex_shader = ShaderCache::instance()->find_or_create(create_params);

        create_params.params.stage = ShaderStage::Vertex;
        create_params.path = "Source/Engine/shaders/DefaultVertex.vx.slang";
        create_params.params.defines.push_back({ "DEPTH_ONLY", "1" });
        auto depth_only_vs = ShaderCache::instance()->find_or_create(create_params);
        if (!pixel_shader)
        {
            pixel_shader = Graphics::get_error_shader_px();
            LOG_ERROR(Graphics, "Failed to find base pixel shader. Using error shader.");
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

        if (!pixel_shader || !vertex_shader || !debug_shader)
        {
            LOG_FATAL(Graphics, "Error shaders did not compile. Check log.");
            return false;
        }

        Material::ConstantBufferData initial_data{};
        initial_data.albedo = float3(1.0);
        initial_data.metalness = 1.0f;
        initial_data.roughness = 1.0f;
        m_resource = Material::create(vertex_shader, pixel_shader, sizeof(Material::ConstantBufferData), (void*)&initial_data);

        m_resource->m_debug_pixel_shader = debug_shader;
        m_resource->m_double_sided = get_init_parameters().double_sided;
        m_resource->m_depth_only_vs = depth_only_vs;

        // Initiate texture loads
        auto const& paths = get_init_parameters().texture_paths;
        constexpr u32 c_texture_type_count = static_cast<u32>(MaterialInitParameters::TextureType::Count);
        for (u32 i = 0; i < c_texture_type_count; ++i)
        {
            auto texture_type = static_cast<MaterialInitParameters::TextureType>(i);
            if (paths[i].empty())
            {
                switch (texture_type)
                {
                    case MaterialInitParameters::TextureType::Albedo:
                        m_resource->m_textures.push_back(TextureHandle::white());
                        break;
                    case MaterialInitParameters::TextureType::MetalnessRoughness:
                        m_resource->m_textures.push_back(TextureHandle::default_roughness());
                        break;
                    case MaterialInitParameters::TextureType::Normal:
                        m_resource->m_textures.push_back(TextureHandle::default_normal());
                        break;
                    case MaterialInitParameters::TextureType::Count:
                        m_resource->m_textures.push_back(TextureHandle::invalid());
                        break;
                    default:
                        break;
                }
            }
            else
            {
                bool is_srgb = (texture_type == MaterialInitParameters::TextureType::Albedo || texture_type == MaterialInitParameters::TextureType::Emissive);
                TextureHandle res = *ResourceLoader::instance()->load<TextureHandle>({ paths[i], is_srgb }, true);
                m_resource->m_textures.push_back(res);
            }
        }
    }

    return m_resource != nullptr;
}

std::string MaterialInitParameters::to_string() const
{
    return name;
}
