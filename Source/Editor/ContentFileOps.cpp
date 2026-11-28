#include "editor.pch.h"
#include "ContentFileOps.h"

#include "core/Logging.h"

namespace ContentFileOps
{

namespace
{

std::string path_to_utf8(std::filesystem::path const& path)
{
    std::u8string const u8 = path.u8string();
    return std::string(reinterpret_cast<char const*>(u8.data()), u8.size());
}

std::filesystem::path utf8_to_path(std::string_view utf8)
{
    return std::filesystem::path(std::u8string_view(reinterpret_cast<char8_t const*>(utf8.data()), utf8.size()));
}

} // namespace

bool is_valid_entry_name(std::string_view name, std::string& out_error)
{
    if (name.empty())
    {
        out_error = "Name cannot be empty.";
        return false;
    }

    if (name == "." || name == "..")
    {
        out_error = "Name cannot be '.' or '..'.";
        return false;
    }

    if (name.front() == ' ' || name.back() == ' ' || name.back() == '.')
    {
        out_error = "Name cannot start/end with spaces or end with a period.";
        return false;
    }

    constexpr std::string_view c_invalid_chars = "/\\:*?\"<>|";
    for (char ch : name)
    {
        if (static_cast<unsigned char>(ch) < 32 || c_invalid_chars.find(ch) != std::string_view::npos)
        {
            out_error = "Name contains invalid characters (/ \\ : * ? \" < > |).";
            return false;
        }
    }

    return true;
}

std::string make_unique_name(std::filesystem::path const& parent_dir, std::string const& base_name, std::string const& extension)
{
    std::error_code ec;
    std::string candidate = base_name + extension;
    if (!std::filesystem::exists(parent_dir / utf8_to_path(candidate), ec))
    {
        return candidate;
    }

    for (u32 i = 2; i < 10000; ++i)
    {
        candidate = fmt::format("{} ({}){}", base_name, i, extension);
        ec.clear();
        if (!std::filesystem::exists(parent_dir / utf8_to_path(candidate), ec))
        {
            return candidate;
        }
    }

    return base_name + "_new" + extension;
}

FileOpResult create_folder(std::filesystem::path const& parent_dir, std::string const& name)
{
    FileOpResult result;
    if (!is_valid_entry_name(name, result.error))
    {
        return result;
    }

    std::error_code ec;
    std::filesystem::path target = parent_dir / utf8_to_path(name);
    if (std::filesystem::exists(target, ec))
    {
        result.error = fmt::format("'{}' already exists.", name);
        return result;
    }

    if (!std::filesystem::create_directory(target, ec) || ec)
    {
        result.error = ec ? ec.message() : fmt::format("Failed to create folder '{}'.", name);
        LOG_ERROR(Unknown, "ContentFileOps::create_folder failed: {}", result.error);
        return result;
    }

    result.ok = true;
    result.result_path = std::move(target);
    return result;
}

FileOpResult rename_entry(std::filesystem::path const& target_path, std::string const& new_name)
{
    FileOpResult result;
    if (!is_valid_entry_name(new_name, result.error))
    {
        return result;
    }

    std::error_code ec;
    if (!std::filesystem::exists(target_path, ec))
    {
        result.error = "Source item no longer exists.";
        return result;
    }

    std::filesystem::path dest = target_path.parent_path() / utf8_to_path(new_name);
    if (dest == target_path)
    {
        result.ok = true;
        result.result_path = dest;
        return result;
    }

    // Allow case-only rename on case-insensitive filesystems, otherwise reject collisions
    bool const same_file = std::filesystem::exists(dest, ec) && !std::filesystem::equivalent(target_path, dest, ec);
    if (same_file)
    {
        result.error = fmt::format("'{}' already exists.", new_name);
        return result;
    }

    ec.clear();
    std::filesystem::rename(target_path, dest, ec);
    if (ec)
    {
        result.error = ec.message();
        LOG_ERROR(Unknown, "ContentFileOps::rename_entry failed: {}", result.error);
        return result;
    }

    result.ok = true;
    result.result_path = std::move(dest);
    return result;
}

FileOpResult duplicate_entry(std::filesystem::path const& target_path)
{
    FileOpResult result;
    std::error_code ec;
    if (!std::filesystem::exists(target_path, ec))
    {
        result.error = "Source item no longer exists.";
        return result;
    }

    bool const is_dir = std::filesystem::is_directory(target_path, ec);
    std::filesystem::path parent = target_path.parent_path();

    std::string new_name;
    if (is_dir)
    {
        new_name = make_unique_name(parent, path_to_utf8(target_path.filename()) + "_copy");
    }
    else
    {
        new_name = make_unique_name(parent, path_to_utf8(target_path.stem()) + "_copy", path_to_utf8(target_path.extension()));
    }

    std::filesystem::path dest = parent / utf8_to_path(new_name);
    std::filesystem::copy_options opts = is_dir
        ? std::filesystem::copy_options::recursive
        : std::filesystem::copy_options::none;

    std::filesystem::copy(target_path, dest, opts, ec);
    if (ec)
    {
        result.error = ec.message();
        LOG_ERROR(Unknown, "ContentFileOps::duplicate_entry failed: {}", result.error);
        return result;
    }

    result.ok = true;
    result.result_path = std::move(dest);
    return result;
}

FileOpResult move_entries(std::vector<std::filesystem::path> const& sources, std::filesystem::path const& dest_folder)
{
    FileOpResult result;
    std::error_code ec;

    if (!std::filesystem::exists(dest_folder, ec) || !std::filesystem::is_directory(dest_folder, ec))
    {
        result.error = "Destination folder does not exist.";
        return result;
    }

    std::filesystem::path const dest_canon = std::filesystem::weakly_canonical(dest_folder, ec);
    result.ok = true;

    for (std::filesystem::path const& src : sources)
    {
        ec.clear();
        if (!std::filesystem::exists(src, ec))
        {
            continue;
        }

        std::filesystem::path const src_canon = std::filesystem::weakly_canonical(src, ec);
        if (src_canon.parent_path() == dest_canon)
        {
            // Already in destination folder
            continue;
        }

        // Prevent moving a folder into itself or one of its own descendants
        if (std::filesystem::is_directory(src_canon, ec))
        {
            std::string const src_str = path_to_utf8(src_canon);
            std::string const dst_str = path_to_utf8(dest_canon);
            if (dst_str == src_str || (dst_str.size() > src_str.size() && dst_str.starts_with(src_str) && (dst_str[src_str.size()] == '\\' || dst_str[src_str.size()] == '/')))
            {
                result.ok = false;
                result.error = fmt::format("Cannot move '{}' into itself or a subfolder.", path_to_utf8(src.filename()));
                continue;
            }
        }

        std::filesystem::path const target = dest_canon / src.filename();
        ec.clear();
        if (std::filesystem::exists(target, ec))
        {
            result.ok = false;
            if (!result.error.empty())
            {
                result.error += "\n";
            }
            result.error += fmt::format("'{}' already exists in destination.", path_to_utf8(src.filename()));
            continue;
        }

        ec.clear();
        std::filesystem::rename(src_canon, target, ec);
        if (ec)
        {
            result.ok = false;
            if (!result.error.empty())
            {
                result.error += "\n";
            }
            result.error += fmt::format("{}: {}", path_to_utf8(src.filename()), ec.message());
            LOG_ERROR(Unknown, "ContentFileOps::move_entries failed for '{}': {}", path_to_utf8(src), ec.message());
        }
    }

    return result;
}

FileOpResult delete_entries(std::vector<std::filesystem::path> const& paths)
{
    FileOpResult result;
    result.ok = true;

    for (std::filesystem::path const& path : paths)
    {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec))
        {
            continue;
        }

        std::filesystem::remove_all(path, ec);
        if (ec)
        {
            result.ok = false;
            if (!result.error.empty())
            {
                result.error += "\n";
            }
            result.error += fmt::format("{}: {}", path_to_utf8(path.filename()), ec.message());
            LOG_ERROR(Unknown, "ContentFileOps::delete_entries failed for '{}': {}", path_to_utf8(path), ec.message());
        }
    }

    return result;
}

} // namespace ContentFileOps
