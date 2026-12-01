#pragma once
#include "ResourceLoader.h"

#include "Graphics/GraphicsResourceHandle.h"
#include <d3d11.h>

enum class TextureType
{
    Tex1D,
    Tex2D,
    Tex3D
};

class Texture final
{
public:
    Texture() = default;
    ~Texture();

    bool load(std::string const& path, bool srgb = true);
    void load_from_memory(u32 width, u32 height, DXGI_FORMAT format, TextureType type, void* data, char const* debug_name = nullptr);
    void load_from_raw(GraphicsResourceHandle resource, bool create_srv = true, bool create_rtv = true, bool create_uav = true, std::string_view debug_name = "");

    void create(D3D11_TEXTURE2D_DESC desc, bool create_srv = true, bool create_rtv = true, bool create_uav = true, std::string_view debug_name = "");

    u32 get_width() const { return m_desc.Width; }
    u32 get_height() const { return m_desc.Height; }

    // #TODO: Abstract texture descriptors to be cross platform
    D3D11_TEXTURE2D_DESC get_desc() const { return m_desc; }

    GraphicsResourceHandle const& get_rtv() const { return m_rtv; }
    GraphicsResourceHandle const& get_srv() const { return m_srv; }
    GraphicsResourceHandle const& get_uav() const { return m_uav; }
    GraphicsResourceHandle const& get_resource() const { return m_resource; }

private:
    GraphicsResourceHandle m_resource;
    GraphicsResourceHandle m_rtv;
    GraphicsResourceHandle m_srv;
    GraphicsResourceHandle m_uav;

    D3D11_TEXTURE2D_DESC m_desc{};
};

struct TextureInitParameters
{
    std::string path;
    bool srgb = true;

    std::string to_string() const { return path; }
};

namespace std
{
template <>
struct hash<TextureInitParameters>
{
    std::size_t operator()(TextureInitParameters const& obj) const
    {
        u32 h = Hash::fnv1a(obj.path, 0);
        h = Hash::fnv1a(obj.srgb, h);
        return std::size_t(h);
    }
};
} // namespace std

class TextureHandle final : public TCachedResource<Texture, TextureInitParameters>
{
public:
    TextureHandle() = default;
    TextureHandle(TextureInitParameters params);

    ~TextureHandle() override = default;

    static TextureHandle const& invalid()
    {
        static TextureHandle s_invalid = {};
        return s_invalid;
    }

    bool is_valid() const { return m_resource != nullptr; }

    bool operator==(TextureHandle const& rhs) const
    {
        return m_resource == rhs.m_resource;
    }

    static void init_default();
    static void deinit();

    // Basic texture resources for when we fail to load specific textures
    static TextureHandle black();
    static TextureHandle white();
    static TextureHandle default_normal();
    static TextureHandle default_roughness();

    bool load(enki::ITaskSet* parent) override;

    void create_from_memory(u32 width, u32 height, DXGI_FORMAT format, TextureType type, void* data);

private:
    enum class DefaultTexture : u32
    {
        Black,
        White,
        Normal,
        Roughness,
        Count
    };
    static std::array<TextureHandle, static_cast<std::size_t>(DefaultTexture::Count)> s_default_textures;
};
