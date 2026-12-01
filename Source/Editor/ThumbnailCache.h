#pragma once

#include <filesystem>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>

class Texture;

struct ThumbnailInfo
{
    ImTextureID texture_id = nullptr;
    u32 source_width = 0;
    u32 source_height = 0;
    bool failed = false;
};

class ThumbnailCache final
{
public:
    static constexpr std::size_t c_max_entries = 192;
    static constexpr u32 c_max_loads_per_frame = 4;
    static constexpr u32 c_max_thumbnail_dim = 128;

    ThumbnailCache() = default;
    ~ThumbnailCache();

    ThumbnailCache(ThumbnailCache const&) = delete;
    ThumbnailCache& operator=(ThumbnailCache const&) = delete;

    void begin_frame();
    void clear();
    void invalidate(std::string const& relative_path);

    // Returns true if the extension is supported for CPU/GPU thumbnail decoding.
    static bool supports_path(std::filesystem::path const& path);

    // Looks up or lazily loads (within per-frame budget) a thumbnail.
    // Returns nullptr if not yet loaded (budget exceeded) or unsupported.
    ThumbnailInfo const* get_or_request(std::string const& relative_path, std::filesystem::path const& absolute_path, s64 last_write_time_seconds);

private:
    struct CachedThumbnail
    {
        std::string key;
        s64 last_write_time_seconds = 0;
        std::unique_ptr<Texture> texture;
        ThumbnailInfo info;
    };

    void evict_if_needed();
    bool decode_and_upload(std::filesystem::path const& absolute_path, CachedThumbnail& out_entry);

    std::list<CachedThumbnail> m_lru;
    std::unordered_map<std::string, std::list<CachedThumbnail>::iterator> m_lookup;
    u32 m_loads_this_frame = 0;
};
