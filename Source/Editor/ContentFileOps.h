#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

struct FileOpResult
{
    bool ok = false;
    std::string error;
    std::filesystem::path result_path;
};

namespace ContentFileOps
{

bool is_valid_entry_name(std::string_view name, std::string& out_error);

std::string make_unique_name(std::filesystem::path const& parent_dir, std::string const& base_name, std::string const& extension = "");

FileOpResult create_folder(std::filesystem::path const& parent_dir, std::string const& name);

FileOpResult rename_entry(std::filesystem::path const& target_path, std::string const& new_name);

FileOpResult duplicate_entry(std::filesystem::path const& target_path);

FileOpResult move_entries(std::vector<std::filesystem::path> const& sources, std::filesystem::path const& dest_folder);

FileOpResult delete_entries(std::vector<std::filesystem::path> const& paths);

} // namespace ContentFileOps
