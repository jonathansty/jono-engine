#pragma once

#include <filesystem>
#include <optional>

#include "rhi_core/hash.h"

namespace gfx
{

struct ShaderKey;

// Content-addressed SPIR-V cache on disk (docs/pipelines.md, "SPIR-V disk cache").
//
//   <root>/index/<identity hash>.idx   one per shader (file + entry point): the dependency list from
//                                      the last successful compile
//   <root>/blobs/<content hash>.spv    compiled SPIR-V, named by the hash of everything that decides it;
//                                      never overwritten
//
// Lookup: read the index, hash the files it lists (plus key and settings), and load the blob with that
// name if it exists. No clean-up yet: delete <root> by hand when it grows too big.
class SpirvDiskCache
{
public:
    // settings_tag describes everything about the compiler that changes its output (Slang version,
    // profile, options). Disables the cache if the folders can't be created.
    void init(std::filesystem::path const& root, std::string settings_tag);

    // On a hit fills out_spirv and out_dependencies and returns true. out_dependencies are paths that can be
    // opened (relative ones resolved against the working directory at init).
    bool load(ShaderKey const& key, std::vector<uint32_t>& out_spirv, std::vector<std::string>& out_dependencies) const;

    // Writes the blob (if it isn't there yet) and points the shader's index at it.
    void store(ShaderKey const& key, std::span<const uint32_t> spirv, std::span<const std::string> dependencies) const;

private:
    // Hash that names the blob. Takes dependencies as stored (see to_stored_path), so the hash doesn't
    // change when the repo moves. Empty if it can't be computed (e.g. a dependency file is missing).
    std::optional<uint64_t> compute_blob_hash(ShaderKey const& key, std::span<const std::string> stored_dependencies) const;

    // Adds a file's contents to the hash. Relative paths are read from m_base_dir. False if the file can't be read.
    bool add_file_contents(Fnv1a64& hash, std::string const& stored_path) const;

    // Dependency paths are stored relative to m_base_dir (forward slashes), so the cache still hits after the
    // repo moves. Paths outside m_base_dir stay absolute.
    std::string to_stored_path(std::string const& path) const;
    std::filesystem::path resolve_stored_path(std::string const& stored_path) const;

    std::filesystem::path get_index_path(ShaderKey const& key) const;
    std::filesystem::path get_blob_path(uint64_t blob_hash) const;

    bool read_index(ShaderKey const& key, std::vector<std::string>& out_dependencies) const;
    void write_index(ShaderKey const& key, std::span<const std::string> dependencies) const;

    std::filesystem::path m_root;
    // The working directory at init (the repo root), the same base ShaderKey::file is relative to.
    std::filesystem::path m_base_dir;
    std::string m_settings_tag;
    bool m_enabled = false;
};

} // namespace gfx
