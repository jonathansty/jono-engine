#include "editor.pch.h"
#include "ContentIndex.h"

#include "core/Logging.h"

#include <algorithm>
#include <cctype>
#include <chrono>

namespace
{

std::string path_to_utf8(std::filesystem::path const& path)
{
    std::u8string const u8 = path.u8string();
    return std::string(reinterpret_cast<char const*>(u8.data()), u8.size());
}

std::string path_to_generic_utf8(std::filesystem::path const& path)
{
    std::u8string const u8 = path.generic_u8string();
    return std::string(reinterpret_cast<char const*>(u8.data()), u8.size());
}

std::string to_lower_ascii(std::string_view input)
{
    std::string result;
    result.reserve(input.size());
    for (char ch : input)
    {
        result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return result;
}

s64 to_unix_seconds(std::filesystem::file_time_type file_time)
{
    auto const sctp = std::chrono::clock_cast<std::chrono::system_clock>(file_time);
    return std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
}

std::string build_resource_path(std::string const& relative_path)
{
    if (relative_path.empty())
    {
        return "res:/";
    }
    return fmt::format("res:/{}", relative_path);
}

std::vector<std::string> tokenize_lower(std::string_view text)
{
    std::vector<std::string> tokens;
    std::string current;
    for (char ch : text)
    {
        if (std::isspace(static_cast<unsigned char>(ch)))
        {
            if (!current.empty())
            {
                tokens.push_back(std::move(current));
                current.clear();
            }
        }
        else
        {
            current.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        }
    }
    if (!current.empty())
    {
        tokens.push_back(std::move(current));
    }
    return tokens;
}

bool matches_tokens(std::string const& haystack_lower, std::vector<std::string> const& tokens)
{
    for (std::string const& token : tokens)
    {
        if (haystack_lower.find(token) == std::string::npos)
        {
            return false;
        }
    }
    return true;
}

} // namespace

AssetType classify_asset_type(std::filesystem::path const& path, bool is_directory)
{
    if (is_directory)
    {
        return AssetType::Folder;
    }

    std::string ext = to_lower_ascii(path_to_utf8(path.extension()));
    if (ext == ".glb" || ext == ".gltf" || ext == ".fbx" || ext == ".obj")
    {
        return AssetType::Model;
    }
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".dds" || ext == ".hdr")
    {
        return AssetType::Texture;
    }
    if (ext == ".material" || ext == ".mat")
    {
        return AssetType::Material;
    }
    if (ext == ".scene")
    {
        return AssetType::Scene;
    }
    if (ext == ".cfg" || ext == ".yaml" || ext == ".yml" || ext == ".json" || ext == ".ini")
    {
        return AssetType::Config;
    }
    if (ext == ".ttf" || ext == ".otf")
    {
        return AssetType::Font;
    }
    if (ext == ".slang" || ext == ".hlsl" || ext == ".hlsli")
    {
        return AssetType::Shader;
    }

    return AssetType::Unknown;
}

char const* asset_type_to_string(AssetType type)
{
    switch (type)
    {
        case AssetType::Folder:
            return "Folder";
        case AssetType::Model:
            return "Model";
        case AssetType::Texture:
            return "Texture";
        case AssetType::Material:
            return "Material";
        case AssetType::Scene:
            return "Scene";
        case AssetType::Config:
            return "Config";
        case AssetType::Font:
            return "Font";
        case AssetType::Shader:
            return "Shader";
        case AssetType::Unknown:
        default:
            return "File";
    }
}

char const* asset_type_to_badge(AssetType type)
{
    switch (type)
    {
        case AssetType::Folder:
            return "DIR";
        case AssetType::Model:
            return "3D";
        case AssetType::Texture:
            return "IMG";
        case AssetType::Material:
            return "MAT";
        case AssetType::Scene:
            return "SCN";
        case AssetType::Config:
            return "CFG";
        case AssetType::Font:
            return "FNT";
        case AssetType::Shader:
            return "SHD";
        case AssetType::Unknown:
        default:
            return "FILE";
    }
}

std::string ContentIndex::normalize_relative_path(std::filesystem::path const& rel_path)
{
    std::string str = path_to_generic_utf8(rel_path);
    if (str == "." || str == "/")
    {
        return {};
    }
    while (str.starts_with("./"))
    {
        str.erase(0, 2);
    }
    while (!str.empty() && str.back() == '/')
    {
        str.pop_back();
    }
    return str;
}

void ContentIndex::rebuild(std::filesystem::path const& root_path)
{
    std::error_code ec;
    std::filesystem::path canonical = std::filesystem::weakly_canonical(root_path, ec);
    m_root_path = ec ? root_path : canonical;

    m_root = std::make_unique<ContentDirectoryNode>();
    m_root->info.name = path_to_utf8(m_root_path.filename());
    if (m_root->info.name.empty())
    {
        m_root->info.name = "Resources";
    }
    m_root->info.name_lower = to_lower_ascii(m_root->info.name);
    m_root->info.relative_path.clear();
    m_root->info.relative_path_lower.clear();
    m_root->info.parent_relative_path.clear();
    m_root->info.resource_path = "res:/";
    m_root->info.absolute_path = m_root_path;
    m_root->info.is_directory = true;
    m_root->info.asset_type = AssetType::Folder;

    if (std::filesystem::exists(m_root_path, ec) && std::filesystem::is_directory(m_root_path, ec))
    {
        populate_directory(*m_root);
    }
    else
    {
        LOG_WARNING(Unknown, "ContentIndex: root directory does not exist: {}", path_to_utf8(m_root_path));
    }

    rebuild_lookup_tables();
    ++m_version;
}

bool ContentIndex::refresh_directory(std::string const& relative_dir)
{
    ContentDirectoryNode* node = find_directory_mutable(relative_dir);
    if (!node)
    {
        rebuild(m_root_path);
        return true;
    }

    std::error_code ec;
    if (!std::filesystem::exists(node->info.absolute_path, ec) || !std::filesystem::is_directory(node->info.absolute_path, ec))
    {
        rebuild(m_root_path);
        return true;
    }

    node->subdirectories.clear();
    node->files.clear();
    populate_directory(*node);

    rebuild_lookup_tables();
    ++m_version;
    return true;
}

ContentDirectoryNode const* ContentIndex::find_directory(std::string const& relative_dir) const
{
    auto it = m_dir_lookup.find(relative_dir);
    if (it != m_dir_lookup.end())
    {
        return it->second;
    }
    return nullptr;
}

ContentDirectoryNode* ContentIndex::find_directory_mutable(std::string const& relative_dir)
{
    auto it = m_dir_lookup.find(relative_dir);
    if (it != m_dir_lookup.end())
    {
        return it->second;
    }
    return nullptr;
}

void ContentIndex::populate_directory(ContentDirectoryNode& node)
{
    std::error_code ec;
    std::filesystem::directory_iterator it(node.info.absolute_path, std::filesystem::directory_options::skip_permission_denied, ec);
    if (ec)
    {
        return;
    }

    for (auto const& dir_entry : it)
    {
        std::error_code entry_ec;
        std::filesystem::path const& entry_path = dir_entry.path();
        std::string entry_name = path_to_utf8(entry_path.filename());

        // Skip hidden VCS metadata directories (e.g. .git)
        if (entry_name == ".git")
        {
            continue;
        }

        bool is_dir = dir_entry.is_directory(entry_ec);
        if (entry_ec)
        {
            continue;
        }

        std::string rel = node.info.relative_path.empty()
            ? entry_name
            : fmt::format("{}/{}", node.info.relative_path, entry_name);

        ContentEntry entry;
        entry.name = std::move(entry_name);
        entry.name_lower = to_lower_ascii(entry.name);
        entry.relative_path = std::move(rel);
        entry.relative_path_lower = to_lower_ascii(entry.relative_path);
        entry.parent_relative_path = node.info.relative_path;
        entry.resource_path = build_resource_path(entry.relative_path);
        entry.absolute_path = entry_path;
        entry.is_directory = is_dir;
        entry.asset_type = classify_asset_type(entry_path, is_dir);

        if (!is_dir)
        {
            u64 size = dir_entry.file_size(entry_ec);
            entry.file_size = entry_ec ? 0 : size;
        }

        entry_ec.clear();
        auto write_time = dir_entry.last_write_time(entry_ec);
        if (!entry_ec)
        {
            entry.last_write_time_seconds = to_unix_seconds(write_time);
        }

        if (is_dir)
        {
            auto child_node = std::make_unique<ContentDirectoryNode>();
            child_node->info = std::move(entry);
            populate_directory(*child_node);
            node.subdirectories.push_back(std::move(child_node));
        }
        else
        {
            node.files.push_back(std::move(entry));
        }
    }

    std::sort(node.subdirectories.begin(), node.subdirectories.end(),
        [](std::unique_ptr<ContentDirectoryNode> const& a, std::unique_ptr<ContentDirectoryNode> const& b)
        {
            return a->info.name_lower < b->info.name_lower;
        });

    std::sort(node.files.begin(), node.files.end(),
        [](ContentEntry const& a, ContentEntry const& b)
        {
            return a.name_lower < b.name_lower;
        });
}

void ContentIndex::rebuild_lookup_tables()
{
    m_dir_lookup.clear();
    m_flat_entries.clear();
    if (m_root)
    {
        index_node_recursive(*m_root);
    }
}

void ContentIndex::index_node_recursive(ContentDirectoryNode& node)
{
    m_dir_lookup.emplace(node.info.relative_path, &node);

    for (auto const& subdir : node.subdirectories)
    {
        m_flat_entries.push_back(&subdir->info);
        index_node_recursive(*subdir);
    }

    for (ContentEntry const& file : node.files)
    {
        m_flat_entries.push_back(&file);
    }
}

void ContentIndex::query_entries(std::string const& current_dir, ContentSearchQuery const& query, std::vector<ContentEntry const*>& out_results) const
{
    out_results.clear();

    if (!m_root)
    {
        return;
    }

    std::vector<std::string> tokens = tokenize_lower(query.text);
    bool const use_recursive = query.is_active() && query.recursive;

    if (!use_recursive)
    {
        ContentDirectoryNode const* dir = find_directory(current_dir);
        if (!dir)
        {
            return;
        }

        for (auto const& subdir : dir->subdirectories)
        {
            if ((query.asset_type_mask & asset_type_bit(subdir->info.asset_type)) == 0)
            {
                continue;
            }
            if (!tokens.empty() && !matches_tokens(subdir->info.name_lower, tokens))
            {
                continue;
            }
            out_results.push_back(&subdir->info);
        }

        for (ContentEntry const& file : dir->files)
        {
            if ((query.asset_type_mask & asset_type_bit(file.asset_type)) == 0)
            {
                continue;
            }
            if (!tokens.empty() && !matches_tokens(file.name_lower, tokens))
            {
                continue;
            }
            out_results.push_back(&file);
        }

        return;
    }

    // Recursive search scoped to current_dir (or whole root if current_dir is empty)
    std::string prefix = current_dir.empty() ? std::string{} : fmt::format("{}/", current_dir);

    for (ContentEntry const* entry : m_flat_entries)
    {
        if (!prefix.empty() && !entry->relative_path.starts_with(prefix))
        {
            continue;
        }
        if ((query.asset_type_mask & asset_type_bit(entry->asset_type)) == 0)
        {
            continue;
        }
        if (!tokens.empty() && !matches_tokens(entry->relative_path_lower, tokens))
        {
            continue;
        }
        out_results.push_back(entry);
    }
}
