#pragma once
#include "ResourceLoader.h"

#include "gfx/rhi.h"

#include <memory>

enum class TextureType
{
    Tex1D,
    Tex2D,
    Tex3D
};

// A GPU image plus the CPU-side bookkeeping to create it. Threading:
//   - load() and load_from_memory() may run on any thread (enkiTS loaders). They decode/copy the pixels there and
//     enqueue the image creation and copy with FrameResources::enqueue_upload. The image itself is created on the
//     graphics thread, inside the upload closure.
//   - create() creates the image synchronously on the calling thread. Only use it on the graphics thread (or before
//     it starts), e.g. for render targets.
//   - is_ready() turns true once the image exists and holds its pixels. Until then get_image() is invalid, so
//     renderers should use a default texture.
//   - get_image() is for the graphics thread only.
//   - get_width/get_height/get_format are set by the loader before the upload is queued; read them after is_ready().
//   - The destructor hands the image to FrameResources::defer_release. Copying is not allowed (the image is owned).
class Texture final
{
public:
    Texture() = default;
    ~Texture();

    Texture(Texture const&) = delete;
    Texture& operator=(Texture const&) = delete;

    bool load(std::string const& path, bool srgb = true);
    void load_from_memory(u32 width, u32 height, gfx::ColorFormat format, TextureType type, void* data, char const* debug_name = nullptr);

    void create(gfx::ImageDesc const& desc);

    u32 get_width() const { return m_width; }
    u32 get_height() const { return m_height; }
    gfx::ColorFormat get_format() const { return m_format; }

    bool is_ready() const;
    gfx::ImageHandle const& get_image() const;

private:
    struct State;

    std::shared_ptr<State> m_state;
    u32 m_width = 0;
    u32 m_height = 0;
    gfx::ColorFormat m_format = gfx::ColorFormat::Undefined;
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

    void create_from_memory(u32 width, u32 height, gfx::ColorFormat format, TextureType type, void* data);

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
