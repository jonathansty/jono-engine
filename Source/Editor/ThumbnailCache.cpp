#include "editor.pch.h"
#include "ThumbnailCache.h"

#include "Engine/core/TextureResource.h"
#include "Engine/GameEngine.h"

#include <stb_image.h>
#include <algorithm>
#include <cctype>
#include <fstream>

namespace
{

std::string extension_lower(std::filesystem::path const& path)
{
    std::u8string const u8 = path.extension().u8string();
    std::string ext(reinterpret_cast<char const*>(u8.data()), u8.size());
    for (char& ch : ext)
    {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return ext;
}

std::vector<u8> downsample_rgba(u8 const* src, u32 src_w, u32 src_h, u32 dst_w, u32 dst_h)
{
    std::vector<u8> dst(static_cast<std::size_t>(dst_w) * dst_h * 4);
    for (u32 y = 0; y < dst_h; ++y)
    {
        u32 const sy0 = (y * src_h) / dst_h;
        u32 const sy1 = std::max(sy0 + 1, ((y + 1) * src_h) / dst_h);
        for (u32 x = 0; x < dst_w; ++x)
        {
            u32 const sx0 = (x * src_w) / dst_w;
            u32 const sx1 = std::max(sx0 + 1, ((x + 1) * src_w) / dst_w);

            u64 sum_r = 0;
            u64 sum_g = 0;
            u64 sum_b = 0;
            u64 sum_a = 0;
            u64 count = 0;

            for (u32 sy = sy0; sy < sy1 && sy < src_h; ++sy)
            {
                for (u32 sx = sx0; sx < sx1 && sx < src_w; ++sx)
                {
                    std::size_t const idx = (static_cast<std::size_t>(sy) * src_w + sx) * 4;
                    sum_r += src[idx + 0];
                    sum_g += src[idx + 1];
                    sum_b += src[idx + 2];
                    sum_a += src[idx + 3];
                    ++count;
                }
            }

            std::size_t const dst_idx = (static_cast<std::size_t>(y) * dst_w + x) * 4;
            if (count > 0)
            {
                dst[dst_idx + 0] = static_cast<u8>(sum_r / count);
                dst[dst_idx + 1] = static_cast<u8>(sum_g / count);
                dst[dst_idx + 2] = static_cast<u8>(sum_b / count);
                dst[dst_idx + 3] = static_cast<u8>(sum_a / count);
            }
        }
    }
    return dst;
}

} // namespace

ThumbnailCache::~ThumbnailCache()
{
    clear();
}

void ThumbnailCache::begin_frame()
{
    m_loads_this_frame = 0;
}

void ThumbnailCache::clear()
{
    m_lookup.clear();
    m_lru.clear();
}

void ThumbnailCache::invalidate(std::string const& relative_path)
{
    auto it = m_lookup.find(relative_path);
    if (it != m_lookup.end())
    {
        m_lru.erase(it->second);
        m_lookup.erase(it);
    }
}

bool ThumbnailCache::supports_path(std::filesystem::path const& path)
{
    std::string const ext = extension_lower(path);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga";
}

ThumbnailInfo const* ThumbnailCache::get_or_request(std::string const& relative_path, std::filesystem::path const& absolute_path, s64 last_write_time_seconds)
{
    if (!supports_path(absolute_path))
    {
        return nullptr;
    }

    auto it = m_lookup.find(relative_path);
    if (it != m_lookup.end())
    {
        if (it->second->last_write_time_seconds == last_write_time_seconds)
        {
            m_lru.splice(m_lru.begin(), m_lru, it->second);
            return &it->second->info;
        }
        // File modified on disk: evict stale thumbnail
        m_lru.erase(it->second);
        m_lookup.erase(it);
    }

    if (m_loads_this_frame >= c_max_loads_per_frame)
    {
        return nullptr;
    }

    RenderInterface* ri = get_ri();
    if (!ri)
    {
        return nullptr;
    }

    ++m_loads_this_frame;

    CachedThumbnail entry;
    entry.key = relative_path;
    entry.last_write_time_seconds = last_write_time_seconds;
    if (!decode_and_upload(absolute_path, entry))
    {
        entry.info.failed = true;
    }

    m_lru.push_front(std::move(entry));
    m_lookup[relative_path] = m_lru.begin();
    evict_if_needed();

    return &m_lru.front().info;
}

void ThumbnailCache::evict_if_needed()
{
    while (m_lru.size() > c_max_entries)
    {
        m_lookup.erase(m_lru.back().key);
        m_lru.pop_back();
    }
}

bool ThumbnailCache::decode_and_upload(std::filesystem::path const& absolute_path, CachedThumbnail& out_entry)
{
    // Read file bytes via std::ifstream(std::filesystem::path) so Unicode paths work reliably on Windows
    std::ifstream file(absolute_path, std::ios::binary | std::ios::ate);
    if (!file.is_open())
    {
        return false;
    }

    std::streamsize const file_size = file.tellg();
    if (file_size <= 0 || file_size > 64 * 1024 * 1024)
    {
        return false;
    }

    file.seekg(0, std::ios::beg);
    std::vector<u8> bytes(static_cast<std::size_t>(file_size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), file_size))
    {
        return false;
    }

    s32 w = 0;
    s32 h = 0;
    s32 comp = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &comp, 4);
    if (!pixels || w <= 0 || h <= 0)
    {
        if (pixels)
        {
            stbi_image_free(pixels);
        }
        return false;
    }

    u32 const src_w = static_cast<u32>(w);
    u32 const src_h = static_cast<u32>(h);
    out_entry.info.source_width = src_w;
    out_entry.info.source_height = src_h;

    u32 upload_w = src_w;
    u32 upload_h = src_h;
    std::vector<u8> resized;
    void* upload_data = pixels;

    if (src_w > c_max_thumbnail_dim || src_h > c_max_thumbnail_dim)
    {
        f32 const scale = std::min(
            static_cast<f32>(c_max_thumbnail_dim) / static_cast<f32>(src_w),
            static_cast<f32>(c_max_thumbnail_dim) / static_cast<f32>(src_h));
        upload_w = std::max<u32>(1, static_cast<u32>(static_cast<f32>(src_w) * scale));
        upload_h = std::max<u32>(1, static_cast<u32>(static_cast<f32>(src_h) * scale));
        resized = downsample_rgba(pixels, src_w, src_h, upload_w, upload_h);
        upload_data = resized.data();
    }

    auto tex = std::make_unique<Texture>();
    tex->load_from_memory(upload_w, upload_h, DXGI_FORMAT_R8G8B8A8_UNORM, TextureType::Tex2D, upload_data, "ContentBrowserThumbnail");
    stbi_image_free(pixels);

    GameEngine* ge = GameEngine::instance();
    if (!ge || !tex->get_srv().is_valid())
    {
        return false;
    }

    out_entry.info.texture_id = ge->get_imgui_texture_id(tex->get_srv());
    out_entry.texture = std::move(tex);
    return out_entry.info.texture_id != nullptr;
}
