#include "rhi.pch.h"
#include "spirv_disk_cache.h"
#include "shader_cache.h"
#include "rhi_core/core_log.h"

#include <fstream>

namespace gfx
{

namespace
{
    // Bump when the index format changes; old index files are then ignored.
    // Dependency paths are relative to the working directory.
    constexpr std::string_view index_header = "spirv-cache-index 1";

    constexpr uint32_t spirv_magic = 0x07230203;

    std::string describe_key(ShaderKey const& key)
    {
        return std::format("{}:{}", key.file, key.entry_point);
    }

    bool read_file(std::filesystem::path const& path, std::string& out_bytes)
    {
        std::ifstream file{ path, std::ios::binary };
        if (!file)
        {
            return false;
        }
        out_bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        return !file.bad();
    }

    // Writes to a temporary file next to the target, then renames it over the target, so a crash or a
    // second instance never sees half a file.
    bool write_file_atomic(std::filesystem::path const& path, const void* data, size_t size)
    {
        std::filesystem::path temp_path = path;
        temp_path += std::format(".{:08x}.tmp", std::random_device{}());

        {
            std::ofstream file{ temp_path, std::ios::binary | std::ios::trunc };
            if (!file)
            {
                return false;
            }
            file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
            if (!file)
            {
                file.close();
                std::error_code ignored;
                std::filesystem::remove(temp_path, ignored);
                return false;
            }
        }

        std::error_code error;
        std::filesystem::rename(temp_path, path, error);
        if (error)
        {
            std::error_code ignored;
            std::filesystem::remove(temp_path, ignored);
            return false;
        }
        return true;
    }
}

void SpirvDiskCache::init(std::filesystem::path const& root, std::string settings_tag)
{
    m_root = root;
    m_settings_tag = std::move(settings_tag);

    std::error_code error;
    m_base_dir = std::filesystem::current_path(error);
    if (error)
    {
        Log::warning(LogCategory::RHI, "[SpirvDiskCache] disabled, could not read the working directory: {}", error.message());
        m_enabled = false;
        return;
    }

    std::filesystem::create_directories(m_root / "index", error);
    if (!error)
    {
        std::filesystem::create_directories(m_root / "blobs", error);
    }

    m_enabled = !error;
    if (m_enabled)
    {
        Log::info(LogCategory::RHI, "[SpirvDiskCache] using '{}' ({})", m_root.generic_string(), m_settings_tag);
    }
    else
    {
        Log::warning(LogCategory::RHI, "[SpirvDiskCache] disabled, could not create '{}': {}", m_root.generic_string(), error.message());
    }
}

bool SpirvDiskCache::load(ShaderKey const& key, std::vector<uint32_t>& out_spirv, std::vector<std::string>& out_dependencies) const
{
    if (!m_enabled)
    {
        return false;
    }

    std::vector<std::string> dependencies;
    if (!read_index(key, dependencies))
    {
        return false;
    }

    std::optional<uint64_t> blob_hash = compute_blob_hash(key, dependencies);
    if (!blob_hash)
    {
        return false;
    }

    std::string bytes;
    if (!read_file(get_blob_path(*blob_hash), bytes))
    {
        return false;
    }

    // A blob that isn't whole SPIR-V words or lacks the magic number is treated as a miss.
    uint32_t magic = 0;
    if (bytes.empty() || bytes.size() % sizeof(uint32_t) != 0 || (std::memcpy(&magic, bytes.data(), sizeof(magic)), magic != spirv_magic))
    {
        Log::warning(LogCategory::RHI, "[SpirvDiskCache] ignoring damaged blob for {}", describe_key(key));
        return false;
    }

    out_spirv.resize(bytes.size() / sizeof(uint32_t));
    std::memcpy(out_spirv.data(), bytes.data(), bytes.size());

    out_dependencies.clear();
    for (std::string const& dependency : dependencies)
    {
        out_dependencies.push_back(resolve_stored_path(dependency).string());
    }
    return true;
}

void SpirvDiskCache::store(ShaderKey const& key, std::span<const uint32_t> spirv, std::span<const std::string> dependencies) const
{
    if (!m_enabled || spirv.empty())
    {
        return;
    }

    std::vector<std::string> stored_dependencies;
    for (std::string const& dependency : dependencies)
    {
        stored_dependencies.push_back(to_stored_path(dependency));
    }

    std::optional<uint64_t> blob_hash = compute_blob_hash(key, stored_dependencies);
    if (!blob_hash)
    {
        return;
    }

    // Content-addressed: a blob with this name already holds exactly this SPIR-V.
    std::filesystem::path blob_path = get_blob_path(*blob_hash);
    std::error_code error;
    if (!std::filesystem::exists(blob_path, error))
    {
        if (!write_file_atomic(blob_path, spirv.data(), spirv.size_bytes()))
        {
            Log::warning(LogCategory::RHI, "[SpirvDiskCache] could not write '{}'", blob_path.generic_string());
            return;
        }
    }

    write_index(key, stored_dependencies);
}

std::optional<uint64_t> SpirvDiskCache::compute_blob_hash(ShaderKey const& key, std::span<const std::string> stored_dependencies) const
{
    // Everything that decides the SPIR-V: compiler settings, which shader, and the contents of every file
    // it was built from. A file that can't be read (deleted, renamed) makes this a miss.
    Fnv1a64 hash;
    hash.add(m_settings_tag);
    hash.add(key.file);
    hash.add(key.entry_point);

    // The shader's own file is normally in the dependency list too; hashing it here as well keeps the key
    // correct even if it isn't.
    if (!add_file_contents(hash, key.file))
    {
        return std::nullopt;
    }

    hash.add_value<uint64_t>(stored_dependencies.size());
    for (std::string const& dependency : stored_dependencies)
    {
        hash.add(dependency);
        if (!add_file_contents(hash, dependency))
        {
            return std::nullopt;
        }
    }
    return hash.value();
}

bool SpirvDiskCache::add_file_contents(Fnv1a64& hash, std::string const& stored_path) const
{
    std::string bytes;
    if (!read_file(resolve_stored_path(stored_path), bytes))
    {
        return false;
    }
    hash.add(bytes);
    return true;
}

std::string SpirvDiskCache::to_stored_path(std::string const& path) const
{
    std::filesystem::path absolute = std::filesystem::path(path);
    if (absolute.is_relative())
    {
        absolute = m_base_dir / absolute;
    }
    absolute = absolute.lexically_normal();

    std::filesystem::path relative = absolute.lexically_relative(m_base_dir);
    // Empty means a different drive or root; a leading ".." means outside the base. Keep those absolute.
    if (relative.empty() || *relative.begin() == "..")
    {
        return absolute.generic_string();
    }
    return relative.generic_string();
}

std::filesystem::path SpirvDiskCache::resolve_stored_path(std::string const& stored_path) const
{
    std::filesystem::path path{ stored_path };
    return path.is_relative() ? m_base_dir / path : path;
}

std::filesystem::path SpirvDiskCache::get_index_path(ShaderKey const& key) const
{
    Fnv1a64 identity;
    identity.add(key.file);
    identity.add(key.entry_point);
    return m_root / "index" / std::format("{:016x}.idx", identity.value());
}

std::filesystem::path SpirvDiskCache::get_blob_path(uint64_t blob_hash) const
{
    return m_root / "blobs" / std::format("{:016x}.spv", blob_hash);
}

// Index format (text, one item per line):
//   spirv-cache-index 1
//   <file>:<entry point>       guards against two identities sharing an index file name
//   <dependency path>          one line per dependency, relative to the working directory if inside it
bool SpirvDiskCache::read_index(ShaderKey const& key, std::vector<std::string>& out_dependencies) const
{
    std::ifstream file{ get_index_path(key) };
    if (!file)
    {
        return false;
    }

    std::string line;
    if (!std::getline(file, line) || line != index_header)
    {
        return false;
    }
    if (!std::getline(file, line) || line != describe_key(key))
    {
        return false;
    }

    out_dependencies.clear();
    while (std::getline(file, line))
    {
        if (!line.empty())
        {
            out_dependencies.push_back(line);
        }
    }
    return !out_dependencies.empty();
}

void SpirvDiskCache::write_index(ShaderKey const& key, std::span<const std::string> dependencies) const
{
    std::string text = std::format("{}\n{}\n", index_header, describe_key(key));
    for (std::string const& dependency : dependencies)
    {
        text += dependency;
        text += '\n';
    }

    std::filesystem::path index_path = get_index_path(key);
    if (!write_file_atomic(index_path, text.data(), text.size()))
    {
        Log::warning(LogCategory::RHI, "[SpirvDiskCache] could not write '{}'", index_path.generic_string());
    }
}

} // namespace gfx
