#include "editor.pch.h"
#include "ThumbnailCache.h"

#include <cctype>

// Thumbnails were decoded and uploaded as D3D11 textures. Until the RHI image upload lands (M2/M3) every thumbnail is
// empty: the cache bookkeeping still runs, and entries come back as failed so the content browser draws its placeholder.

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
    UNREFERENCED_PARAMETER(absolute_path);
    UNREFERENCED_PARAMETER(out_entry);
    return false; // ported in M2/M3: decode (stb_image) and upload a downsampled RHI image
}
