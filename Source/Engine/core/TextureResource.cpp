#include "engine.pch.h"

#include "TextureResource.h"

#include "GameEngine.h"

#include <stb_image.h>
#include <algorithm>

std::array<TextureHandle, static_cast<std::size_t>(TextureHandle::DefaultTexture::Count)> TextureHandle::s_default_textures;

TextureHandle::TextureHandle(TextureInitParameters params)
  : TCachedResource(params)
{
}

void TextureHandle::init_default()
{
    TextureHandle::black();
    TextureHandle::white();
    TextureHandle::default_normal();
    TextureHandle::default_roughness();
}

void TextureHandle::deinit()
{
    for (std::size_t i = 0; i < static_cast<std::size_t>(DefaultTexture::Count); ++i)
    {
        s_default_textures[i] = TextureHandle::invalid();
    }
}

TextureHandle TextureHandle::black()
{
    auto& tex = s_default_textures[static_cast<std::size_t>(DefaultTexture::Black)];
    if (!tex.is_valid())
    {
        tex = TextureHandle();
        std::array<u32, 4 * 4> data{};
        std::fill(data.begin(), data.end(), 0);
        tex.create_from_memory(4, 4, DXGI_FORMAT_R8G8B8A8_UNORM, TextureType::Tex2D, data.data());
    }

    return tex;
}

TextureHandle TextureHandle::white()
{
    auto& white_tex = s_default_textures[static_cast<std::size_t>(DefaultTexture::White)];
    if (!white_tex.is_valid())
    {
        white_tex = TextureHandle();
        std::array<u32, 4 * 4> data{};
        std::fill(data.begin(), data.end(), 0xFFFFFFFF);
        white_tex.create_from_memory(4, 4, DXGI_FORMAT_R8G8B8A8_UNORM, TextureType::Tex2D, data.data());
    }
    return white_tex;
}

TextureHandle TextureHandle::default_normal()
{
    auto& normal_tex = s_default_textures[static_cast<std::size_t>(DefaultTexture::Normal)];
    if (!normal_tex.is_valid())
    {
        normal_tex = TextureHandle();
        std::array<u32, 16> data{};
        std::fill(data.begin(), data.end(), 0xFFFF7D7D);
        normal_tex.create_from_memory(4, 4, DXGI_FORMAT_R8G8B8A8_UNORM, TextureType::Tex2D, data.data());
    }
    return normal_tex;
}

TextureHandle TextureHandle::default_roughness()
{
    auto& tex = s_default_textures[static_cast<std::size_t>(DefaultTexture::Roughness)];
    if (!tex.is_valid())
    {
        tex = TextureHandle();
        std::array<u32, 16> data{};
        std::fill(data.begin(), data.end(), 0xFF007DFF);
        tex.create_from_memory(4, 4, DXGI_FORMAT_R8G8B8A8_UNORM, TextureType::Tex2D, data.data());
    }
    return tex;
}

bool TextureHandle::load(enki::ITaskSet* parent)
{
    auto const& params = get_init_parameters();
    m_resource = std::make_shared<Texture>();
    return m_resource->load(params.path, params.srgb);
}

void TextureHandle::create_from_memory(u32 width, u32 height, DXGI_FORMAT format, TextureType type, void* data)
{
    m_resource = std::make_shared<Texture>();
    m_resource->load_from_memory(width, height, format, type, data);

    set_status(ResourceStatus::Loaded);
}

void Texture::load_from_memory(u32 width, u32 height, DXGI_FORMAT format, TextureType type, void* data, char const* debug_name)
{
    RenderInterface* ri = get_ri();
    if (!ri)
        return;

    m_desc = CD3D11_TEXTURE2D_DESC(format, width, height);
    m_desc.MipLevels = m_desc.ArraySize = 1;

    m_resource = ri->create_texture(m_desc, data, debug_name ? debug_name : "Texture::load_from_memory");
    ASSERT(m_resource.is_valid());

    D3D11_SRV_DIMENSION dim = D3D11_SRV_DIMENSION_UNKNOWN;
    switch (type)
    {
        case TextureType::Tex1D:
            dim = D3D11_SRV_DIMENSION_TEXTURE1D;
            break;
        case TextureType::Tex2D:
            dim = D3D11_SRV_DIMENSION_TEXTURE2D;
            break;
        case TextureType::Tex3D:
            dim = D3D11_SRV_DIMENSION_TEXTURE3D;
            break;
        default:
            break;
    }

    CD3D11_SHADER_RESOURCE_VIEW_DESC view_desc = CD3D11_SHADER_RESOURCE_VIEW_DESC(dim, format);
    m_srv = ri->create_shader_resource_view(m_resource, view_desc, debug_name ? debug_name : "Texture::load_from_memory");
}

void Texture::load_from_raw(GraphicsResourceHandle resource, bool create_srv, bool create_rtv, bool create_uav, std::string_view debug_name)
{
    m_resource = resource;
    m_desc = get_ri()->get_texture_2d_desc(m_resource);

    if (create_srv)
    {
        m_srv = get_ri()->create_shader_resource_view(m_resource, debug_name);
    }

    if (create_rtv)
    {
        m_rtv = get_ri()->create_render_target_view(m_resource, debug_name);
    }

    if (create_uav)
    {
        m_uav = get_ri()->create_unordered_access_view(m_resource, debug_name);
    }
}

void Texture::create(D3D11_TEXTURE2D_DESC desc, bool create_srv /*= true*/, bool create_rtv /*= true*/, bool create_uav /*= true*/, std::string_view debug_name /*= ""*/)
{
    m_resource = get_ri()->create_texture(desc, nullptr, debug_name);
    m_desc = get_ri()->get_texture_2d_desc(m_resource);

    if (create_srv)
    {
        m_srv = get_ri()->create_shader_resource_view(m_resource, debug_name);
    }

    if (create_rtv)
    {
        m_rtv = get_ri()->create_render_target_view(m_resource, debug_name);
    }

    if (create_uav)
    {
        m_uav = get_ri()->create_unordered_access_view(m_resource, debug_name);
    }
}

Texture::~Texture()
{
    get_ri()->release_resource(m_resource);
    get_ri()->release_resource(m_srv);
    get_ri()->release_resource(m_rtv);
    get_ri()->release_resource(m_uav);
}

bool Texture::load(std::string const& path, bool srgb)
{
    s32 x, y, comp;

    std::string p = get_global_context()->m_platform_io->resolve_path(path);
    stbi_uc* data = stbi_load(p.c_str(), &x, &y, &comp, 4);
    ASSERTMSG(data, "Failed to load image from {}", path);

    DXGI_FORMAT format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    load_from_memory(static_cast<u32>(x), static_cast<u32>(y), format, TextureType::Tex2D, (void*)data, path.c_str());
    stbi_image_free(data);

    return true;
}
