#include "engine.pch.h"

#include "TextureResource.h"

#include "GameEngine.h"
#include "Graphics/GpuDevice.h"

#include <stb_image.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

namespace
{

// Only the formats the engine uses for textures. DDS/BC-compressed files are not supported (stb_image does not read them).
u64 bytes_per_pixel(gfx::ColorFormat format)
{
    switch (format)
    {
        case gfx::ColorFormat::B8G8R8A8Srgb:
        case gfx::ColorFormat::B8G8R8A8Unorm:
        case gfx::ColorFormat::R8G8B8A8Srgb:
        case gfx::ColorFormat::R8G8B8A8Unorm:
        case gfx::ColorFormat::R32Uint:
        case gfx::ColorFormat::R32Sfloat:
        case gfx::ColorFormat::R16G16Uint:
            return 4;
        case gfx::ColorFormat::R8G8Unorm:
        case gfx::ColorFormat::R16Unorm:
            return 2;
        case gfx::ColorFormat::R16G16B16A16Sfloat:
            return 8;
        case gfx::ColorFormat::R32G32B32A32Sfloat:
            return 16;
        default:
            break;
    }
    ASSERTMSG(false, "Unsupported texture format for upload: {}", static_cast<u32>(format));
    return 0;
}

} // namespace

// Shared between the Texture and the upload closure, so the closure stays valid if the Texture dies first.
struct Texture::State
{
    std::mutex cs;                // guards image and is_destroyed
    gfx::ImageHandle image;       // created and written on the graphics thread (or by create())
    std::atomic<bool> is_ready{ false };
    bool is_destroyed = false;    // set by ~Texture; a closure that runs later does nothing
};

Texture::~Texture()
{
    if (!m_state)
    {
        return;
    }

    gfx::ImageHandle image;
    {
        std::lock_guard lock(m_state->cs);
        m_state->is_destroyed = true;
        m_state->is_ready.store(false, std::memory_order_release);
        image = std::move(m_state->image);
    }

    // If the image never got created (upload still queued) there is nothing to release; the closure sees is_destroyed.
    if (image)
    {
        if (Graphics::GpuDevice* device = get_gpu_device())
        {
            device->frame().defer_release(std::move(image));
        }
        // Without a device (shutdown) the handle simply drops here.
    }
}

bool Texture::is_ready() const
{
    return m_state && m_state->is_ready.load(std::memory_order_acquire);
}

gfx::ImageHandle const& Texture::get_image() const
{
    static gfx::ImageHandle const s_empty;
    return m_state ? m_state->image : s_empty;
}

bool Texture::load(std::string const& path, bool srgb)
{
    s32 x, y, comp;

    std::string p = get_global_context()->m_platform_io->resolve_path(path);
    stbi_uc* data = stbi_load(p.c_str(), &x, &y, &comp, 4);
    ASSERTMSG(data, "Failed to load image from {}", path);
    if (!data)
    {
        return false;
    }

    gfx::ColorFormat format = srgb ? gfx::ColorFormat::R8G8B8A8Srgb : gfx::ColorFormat::R8G8B8A8Unorm;
    load_from_memory(static_cast<u32>(x), static_cast<u32>(y), format, TextureType::Tex2D, (void*)data, path.c_str());
    stbi_image_free(data);

    return true;
}

void Texture::load_from_memory(u32 width, u32 height, gfx::ColorFormat format, TextureType type, void* data, char const* debug_name)
{
    // The D3D path always made a Texture2D (TextureType only picked the SRV dimension), so the image is 2D too.
    (void)type;

    Graphics::GpuDevice* device = get_gpu_device();
    // Needs the GpuDevice: default textures are created after it (TextureHandle::init_default).
    ASSERT(device);
    ASSERT(data);
    if (!device || !data)
    {
        return;
    }

    // Copy the pixels now: the caller's buffer (e.g. the stb_image one) is freed when this returns.
    u64 const size = static_cast<u64>(width) * height * bytes_per_pixel(format);
    std::vector<u8> pixels(size);
    std::memcpy(pixels.data(), data, size);

    m_state = std::make_shared<State>();
    m_width = width;
    m_height = height;
    m_format = format;

    std::string name = debug_name ? debug_name : "Texture::load_from_memory";
    device->frame().enqueue_upload([state = m_state, name = std::move(name), pixels = std::move(pixels), width, height, format](Graphics::UploadContext& ctx) {
        std::lock_guard lock(state->cs);
        if (state->is_destroyed)
        {
            return;
        }

        state->image = gfx::g_RHI->create_image(gfx::ImageDesc{
            .debug_name = name,
            .width = width,
            .height = height,
            .format = format,
            .usage = gfx::ImageUsageFlagBits::Sampled | gfx::ImageUsageFlagBits::TransferDst,
        });
        ctx.upload_image(state->image, 0, 0, pixels.data(), pixels.size());
        state->is_ready.store(true, std::memory_order_release);
    });
}

void Texture::create(gfx::ImageDesc const& desc)
{
    m_state = std::make_shared<State>();
    m_state->image = gfx::g_RHI->create_image(desc);
    m_state->is_ready.store(true, std::memory_order_release);

    m_width = desc.width;
    m_height = desc.height;
    m_format = desc.format;
}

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
        tex.create_from_memory(4, 4, gfx::ColorFormat::R8G8B8A8Unorm, TextureType::Tex2D, data.data());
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
        white_tex.create_from_memory(4, 4, gfx::ColorFormat::R8G8B8A8Unorm, TextureType::Tex2D, data.data());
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
        normal_tex.create_from_memory(4, 4, gfx::ColorFormat::R8G8B8A8Unorm, TextureType::Tex2D, data.data());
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
        tex.create_from_memory(4, 4, gfx::ColorFormat::R8G8B8A8Unorm, TextureType::Tex2D, data.data());
    }
    return tex;
}

bool TextureHandle::load(enki::ITaskSet* parent)
{
    auto const& params = get_init_parameters();
    m_resource = std::make_shared<Texture>();
    return m_resource->load(params.path, params.srgb);
}

void TextureHandle::create_from_memory(u32 width, u32 height, gfx::ColorFormat format, TextureType type, void* data)
{
    m_resource = std::make_shared<Texture>();
    m_resource->load_from_memory(width, height, format, type, data);

    set_status(ResourceStatus::Loaded);
}
