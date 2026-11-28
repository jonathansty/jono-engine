#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

enum class AssetType : u32
{
    Folder = 0,
    Model,
    Texture,
    Material,
    Scene,
    Config,
    Font,
    Shader,
    Unknown,
    Count
};

constexpr u32 asset_type_bit(AssetType type)
{
    return 1u << static_cast<u32>(type);
}

constexpr u32 c_all_asset_types_mask = (1u << static_cast<u32>(AssetType::Count)) - 1u;

AssetType classify_asset_type(std::filesystem::path const& path, bool is_directory);
char const* asset_type_to_string(AssetType type);
char const* asset_type_to_badge(AssetType type);

struct ContentEntry
{
    std::string name;
    std::string name_lower;
    std::string relative_path;
    std::string relative_path_lower;
    std::string parent_relative_path;
    std::string resource_path;
    std::filesystem::path absolute_path;
    bool is_directory = false;
    AssetType asset_type = AssetType::Unknown;
    u64 file_size = 0;
    s64 last_write_time_seconds = 0;
};

struct ContentDirectoryNode
{
    ContentEntry info;
    std::vector<std::unique_ptr<ContentDirectoryNode>> subdirectories;
    std::vector<ContentEntry> files;
};

struct ContentSearchQuery
{
    std::string text;
    bool recursive = true;
    u32 asset_type_mask = c_all_asset_types_mask;

    bool is_active() const
    {
        return !text.empty() || asset_type_mask != c_all_asset_types_mask;
    }
};

class ContentIndex final
{
public:
    ContentIndex() = default;
    ~ContentIndex() = default;

    ContentIndex(ContentIndex const&) = delete;
    ContentIndex& operator=(ContentIndex const&) = delete;

    void rebuild(std::filesystem::path const& root_path);
    bool refresh_directory(std::string const& relative_dir);

    ContentDirectoryNode const* get_root() const { return m_root.get(); }
    ContentDirectoryNode const* find_directory(std::string const& relative_dir) const;

    std::filesystem::path const& get_root_path() const { return m_root_path; }
    u64 get_version() const { return m_version; }

    void query_entries(std::string const& current_dir, ContentSearchQuery const& query, std::vector<ContentEntry const*>& out_results) const;

    static std::string normalize_relative_path(std::filesystem::path const& rel_path);

private:
    ContentDirectoryNode* find_directory_mutable(std::string const& relative_dir);
    void populate_directory(ContentDirectoryNode& node);
    void rebuild_lookup_tables();
    void index_node_recursive(ContentDirectoryNode& node);

    std::filesystem::path m_root_path;
    std::unique_ptr<ContentDirectoryNode> m_root;
    std::unordered_map<std::string, ContentDirectoryNode*> m_dir_lookup;
    std::vector<ContentEntry const*> m_flat_entries;
    u64 m_version = 0;
};
