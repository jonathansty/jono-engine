#pragma once

#include <mutex>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <slang/slang.h>
#include <slang/slang-com-ptr.h>

// gfx_types.h needs the flag types first, and both need vk:: and glm.
#include "gfx_prelude.h"
#include "gfx_flags.h"
#include "gfx_types.h"
#include "spirv_disk_cache.h"

namespace gfx
{

// One preprocessor define, name=value. An empty value means the macro expands to nothing.
struct ShaderDefine
{
    std::string name;
    std::string value;

    bool operator==(ShaderDefine const&) const = default;
};

// What makes a shader unique. Owns its strings, since the cache outlives the code that registered it.
struct ShaderKey
{
    std::string file;
    std::string entry_point;
    // SLANG_STAGE_NONE means "don't check the stage" (Slang accepts the entry point's own attribute).
    SlangStage stage = SLANG_STAGE_NONE;
    // Sorted by name, then value, so the same set of defines always gives the same key.
    std::vector<ShaderDefine> defines;

    bool operator==(ShaderKey const&) const = default;
};

struct ShaderKeyHash
{
    size_t operator()(ShaderKey const& key) const;
};

// Compiles every shader registered at startup and keeps the SPIR-V, so pipelines can be built (and rebuilt
// on reload) without going back to the source. Each distinct define set gets its own Slang session, since
// Slang takes macros per session. All public calls are serialized by one mutex.
// API-neutral: holds SPIR-V and file lists, no Vulkan types.
class ShaderCache
{
public:
    // The program's one shader cache. init() at engine startup, deinit() at shutdown.
    static ShaderCache& get();

    void init();

public:
    void create_local_session();

    void deinit();

    // Compiles the shader the first time it is registered. Registering the same file + entry point + stage +
    // defines again returns the existing handle.
    ShaderHandle register_shader(std::string_view file, std::string_view entry_point,
        SlangStage stage = SLANG_STAGE_NONE, std::span<const ShaderDefine> defines = {});

    // Compiled SPIR-V. Empty if the shader failed to compile.
    // The span points into the cache: it is invalidated by the next register_shader or reload.
    std::span<const uint32_t> get_spirv(ShaderHandle handle) const;

    // Every source file the shader was built from: its own file plus everything it imports.
    std::span<const std::string> get_dependencies(ShaderHandle handle) const;

    // "file:entry_point" for logging, or "<invalid shader>".
    std::string describe(ShaderHandle handle) const;

    // Logs totals since init(): shaders compiled, cache hits and time per compile step.
    void log_stats() const;

    // Reload step 1 (docs/pipelines.md, 1b): recompile every registered shader.
    // Returns false, and keeps all the old SPIR-V, if any shader fails to compile.
    bool reload_all();

    // Reload step 2 (docs/pipelines.md, 1c): recompile only shaders whose files changed.
    // Returns the shaders that were recompiled, so the pipelines using them can be rebuilt.
    std::vector<ShaderHandle> reload_changed();

private:
    struct Entry
    {
        ShaderKey key;
        std::vector<uint32_t> spirv;
        std::vector<std::string> dependencies;
    };

    // Compiles one shader with the session for its defines. On success fills spirv and dependencies.
    // Caller holds m_mutex.
    bool compile(ShaderKey const& key, std::vector<uint32_t>& out_spirv, std::vector<std::string>& out_dependencies);

    // Returns the session for a define set, creating it on first use. Caller holds m_mutex.
    slang::ISession* get_session_locked(std::span<const ShaderDefine> defines);
    Slang::ComPtr<slang::ISession> create_session_locked(std::span<const ShaderDefine> defines);

    // Drops every session (so modules are read from disk again) and creates the default one. Caller holds m_mutex.
    void reset_sessions_locked();

    // Timing totals for log_stats(), in ms.
    struct Stats
    {
        uint32_t compiled = 0;
        uint32_t failed = 0;
        uint32_t cache_hits = 0;
        uint32_t disk_hits = 0;      // Loaded from the SPIR-V disk cache instead of compiled.
        double disk_load_ms = 0.0;   // All disk cache lookups, hits and misses.
        double disk_store_ms = 0.0;
        double global_session_ms = 0.0;
        double session_ms = 0.0;
        double read_ms = 0.0;
        double load_ms = 0.0;
        double link_ms = 0.0;
        double codegen_ms = 0.0;
        double register_ms = 0.0; // Whole register_shader calls, including cache hits.
    };
    Stats m_stats;

    SpirvDiskCache m_disk_cache;

    // Guards everything below, including Slang (sessions are not thread safe).
    mutable std::mutex m_mutex;

    std::vector<Entry> m_entries;
    std::unordered_map<ShaderKey, ShaderHandle, ShaderKeyHash> m_lookup;

    Slang::ComPtr<slang::IGlobalSession> m_global_session;
    // Keyed by the canonical "name=value;" text of the define set. The empty key is the no-defines session.
    std::unordered_map<std::string, Slang::ComPtr<slang::ISession>> m_sessions;
};

} // namespace gfx
