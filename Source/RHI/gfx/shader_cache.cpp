#include "rhi.pch.h"
#include "shader_cache.h"
#include "rhi.h"
#include "rhi_core/core_log.h"
#include "rhi_core/core_helpers.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <tuple>

namespace gfx
{

namespace
{
    // Canonical text for a define set, "name=value;" per define. Used for session lookup, logs and the disk key.
    std::string defines_text(std::span<const ShaderDefine> defines)
    {
        std::string text;
        for (ShaderDefine const& define : defines)
        {
            text += std::format("{}={};", define.name, define.value);
        }
        return text;
    }

    // Copy of the defines in key order, so equal define sets compare and hash equal.
    std::vector<ShaderDefine> sorted_defines(std::span<const ShaderDefine> defines)
    {
        std::vector<ShaderDefine> sorted(defines.begin(), defines.end());
        std::sort(sorted.begin(), sorted.end(), [](ShaderDefine const& a, ShaderDefine const& b)
        {
            return std::tie(a.name, a.value) < std::tie(b.name, b.value);
        });
        return sorted;
    }

    // The SPIR-V disk cache names its files by file + entry point only. Stage and defines are folded into the
    // entry point text here so two shaders that differ only in those don't share a cached blob.
    // #TODO: give SpirvDiskCache the whole ShaderKey so this hack can go.
    ShaderKey disk_key(ShaderKey const& key)
    {
        ShaderKey out = key;
        out.entry_point = std::format("{}|stage {}|{}", key.entry_point, int(key.stage), defines_text(key.defines));
        return out;
    }
}

size_t ShaderKeyHash::operator()(ShaderKey const& key) const
{
    // Combine hashes (boost::hash_combine style).
    auto combine = [](size_t& seed, size_t value)
    {
        seed ^= value + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
    };

    size_t hash = std::hash<std::string>{}(key.file);
    combine(hash, std::hash<std::string>{}(key.entry_point));
    combine(hash, std::hash<int>{}(int(key.stage)));
    for (ShaderDefine const& define : key.defines)
    {
        combine(hash, std::hash<std::string>{}(define.name));
        combine(hash, std::hash<std::string>{}(define.value));
    }
    return hash;
}

ShaderCache& ShaderCache::get()
{
    static ShaderCache s_instance;
    return s_instance;
}

namespace
{
    // Compiler settings. Used both to set up the Slang session and to build the disk cache's settings
    // tag, so a change here also changes every cache key.
    constexpr const char* spirv_profile = "spirv_1_4";
    constexpr SlangOptimizationLevel optimization_level = SLANG_OPTIMIZATION_LEVEL_HIGH;
    constexpr SlangDebugInfoLevel debug_info_level = SLANG_DEBUG_INFO_LEVEL_STANDARD;
    constexpr SlangMatrixLayoutMode matrix_layout = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
    // SPV_EXT_descriptor_heap: DescriptorHandle<T> and ResourceDescriptorHeap/SamplerDescriptorHeap index the
    // bound descriptor heaps directly. Heap strides are left at Slang's default (0), which emits
    // OpConstantSizeOfEXT so the driver fills in the descriptor size and the SPIR-V stays device independent.
    constexpr const char* spirv_capability = "spvDescriptorHeapEXT";

    constexpr const char* disk_cache_root = "build/shader_cache";

    // The descriptor heap capability is only requested when the device was created with descriptor heaps,
    // otherwise Slang would emit SPIR-V the device can't consume.
    bool device_has_descriptor_heap()
    {
        return g_RHI && g_RHI->get_device_features().descriptor_heap;
    }
}

void ShaderCache::init()
{
    std::scoped_lock lock(m_mutex);

    m_disk_cache.init(disk_cache_root, std::format("slang {}; profile {}; capability {}; emit-spirv-directly 1; optimization {}; debug-info {}; matrix-layout {}",
        spGetBuildTagString(), spirv_profile, device_has_descriptor_heap() ? spirv_capability : "none", int(optimization_level), int(debug_info_level), int(matrix_layout)));

    Stopwatch timer;
    slang::createGlobalSession(m_global_session.writeRef());
    m_stats.global_session_ms = timer.elapsed_ms();
    Log::info(LogCategory::RHI, "[ShaderCache] created global slang session in {:.2f} ms", m_stats.global_session_ms);
    timer.reset();

    // Create the default session (no defines).
    // Application only supports spirv targets
    reset_sessions_locked();
    m_stats.session_ms = timer.elapsed_ms();
    Log::info(LogCategory::RHI, "[ShaderCache] created slang session in {:.2f} ms", m_stats.session_ms);
}

void ShaderCache::create_local_session()
{
    std::scoped_lock lock(m_mutex);
    reset_sessions_locked();
}

void ShaderCache::reset_sessions_locked()
{
    m_sessions.clear();
    get_session_locked({});
}

slang::ISession* ShaderCache::get_session_locked(std::span<const ShaderDefine> defines)
{
    std::string const text = defines_text(defines);
    if (auto it = m_sessions.find(text); it != m_sessions.end())
    {
        return it->second.get();
    }

    Slang::ComPtr<slang::ISession> session = create_session_locked(defines);
    slang::ISession* raw = session.get();
    m_sessions.emplace(text, session);
    return raw;
}

Slang::ComPtr<slang::ISession> ShaderCache::create_session_locked(std::span<const ShaderDefine> defines)
{
    auto slangTargets{ std::to_array<slang::TargetDesc>({
           {
               .format = SLANG_SPIRV,
               .profile = m_global_session->findProfile(spirv_profile)
           }
       })
    };

    std::vector<slang::CompilerOptionEntry> slangOptions{
        { slang::CompilerOptionName::EmitSpirvDirectly,{ slang::CompilerOptionValueKind::Int, 1 } },
        { slang::CompilerOptionName::Optimization,{ slang::CompilerOptionValueKind::Int, optimization_level } },
        { slang::CompilerOptionName::DebugInformation,{ slang::CompilerOptionValueKind::Int, debug_info_level } }
    };

    if (device_has_descriptor_heap())
    {
        SlangCapabilityID const descriptor_heap_capability = m_global_session->findCapability(spirv_capability);
        if (descriptor_heap_capability == SLANG_CAPABILITY_UNKNOWN)
        {
            Log::error(LogCategory::RHI, "[ShaderCache] slang doesn't know capability '{}'", spirv_capability);
        }
        slangOptions.push_back({ slang::CompilerOptionName::Capability,{ slang::CompilerOptionValueKind::Int, descriptor_heap_capability } });
    }

    std::vector<slang::PreprocessorMacroDesc> macros;
    macros.reserve(defines.size());
    for (ShaderDefine const& define : defines)
    {
        macros.push_back(slang::PreprocessorMacroDesc{ .name = define.name.c_str(), .value = define.value.c_str() });
    }

    slang::SessionDesc session_desc{
        .targets = slangTargets.data(),
        .targetCount = SlangInt(slangTargets.size()),
        .defaultMatrixLayoutMode = matrix_layout,
        .compilerOptionEntries = slangOptions.data(),
        .compilerOptionEntryCount = uint32_t(slangOptions.size())
    };
    // Set by assignment, not in the initializer above, so the designated-initializer order doesn't have to match the header.
    session_desc.preprocessorMacros = macros.empty() ? nullptr : macros.data();
    session_desc.preprocessorMacroCount = SlangInt(macros.size());

    Slang::ComPtr<slang::ISession> session;
    SlangResult result = m_global_session->createSession(session_desc, session.writeRef());
    if (SLANG_FAILED(result))
    {
        Log::error(LogCategory::RHI, "[ShaderCache] failed to create slang session (result 0x{:08X}) with {} defines", (uint32_t)result, macros.size());
    }
    return session;
}

void ShaderCache::log_stats() const
{
    std::scoped_lock lock(m_mutex);
    Log::info(LogCategory::RHI, "[ShaderCache] stats: {} compiled ({} failed), {} cache hits, {} disk hits, global session {:.2f} ms, session {:.2f} ms, "
        "compile {:.2f} ms (read {:.2f}, load {:.2f}, link {:.2f}, codegen {:.2f}), disk load {:.2f} ms, disk store {:.2f} ms, register total {:.2f} ms",
        m_stats.compiled, m_stats.failed, m_stats.cache_hits, m_stats.disk_hits, m_stats.global_session_ms, m_stats.session_ms,
        m_stats.read_ms + m_stats.load_ms + m_stats.link_ms + m_stats.codegen_ms,
        m_stats.read_ms, m_stats.load_ms, m_stats.link_ms, m_stats.codegen_ms,
        m_stats.disk_load_ms, m_stats.disk_store_ms, m_stats.register_ms);
}

void ShaderCache::deinit()
{
    std::scoped_lock lock(m_mutex);
    m_entries.clear();
    m_lookup.clear();
    m_stats = {};
    m_sessions.clear();
    m_global_session = nullptr;
}

ShaderHandle ShaderCache::register_shader(std::string_view file, std::string_view entry_point, SlangStage stage, std::span<const ShaderDefine> defines)
{
    std::scoped_lock lock(m_mutex);
    Stopwatch register_timer;

    ShaderKey key{
        .file = std::string(file),
        .entry_point = std::string(entry_point),
        .stage = stage,
        .defines = sorted_defines(defines)
    };
    if (auto it = m_lookup.find(key); it != m_lookup.end())
    {
        ++m_stats.cache_hits;
        m_stats.register_ms += register_timer.elapsed_ms();
        Log::verbose(LogCategory::RHI, "[ShaderCache] {}:{} already registered", key.file, key.entry_point);
        return it->second;
    }

    Entry entry{ .key = key };

    Stopwatch disk_timer;
    const bool disk_hit = m_disk_cache.load(disk_key(entry.key), entry.spirv, entry.dependencies);
    m_stats.disk_load_ms += disk_timer.elapsed_ms();

    if (disk_hit)
    {
        ++m_stats.disk_hits;
    }
    else if (compile(entry.key, entry.spirv, entry.dependencies))
    {
        ++m_stats.compiled;

        disk_timer.reset();
        m_disk_cache.store(disk_key(entry.key), entry.spirv, entry.dependencies);
        m_stats.disk_store_ms += disk_timer.elapsed_ms();
    }
    else
    {
        ++m_stats.failed;
        Log::error(LogCategory::RHI, "ShaderCache: failed to compile '{}' entry '{}'", key.file, key.entry_point);
    }

    ShaderHandle handle{ .index = static_cast<uint32_t>(m_entries.size()) };
    m_entries.push_back(std::move(entry));
    m_lookup.emplace(std::move(key), handle);

    const double register_ms = register_timer.elapsed_ms();
    m_stats.register_ms += register_ms;
    Log::info(LogCategory::RHI, "[ShaderCache] registered {}:{} in {:.2f} ms ({}, {} bytes SPIR-V, {} dependency files)",
        m_entries[handle.index].key.file, m_entries[handle.index].key.entry_point, register_ms,
        disk_hit ? "from disk" : "compiled",
        m_entries[handle.index].spirv.size() * sizeof(uint32_t), m_entries[handle.index].dependencies.size());
    return handle;
}

std::span<const uint32_t> ShaderCache::get_spirv(ShaderHandle handle) const
{
    std::scoped_lock lock(m_mutex);
    if (!handle.is_valid() || handle.index >= m_entries.size())
    {
        return {};
    }
    return m_entries[handle.index].spirv;
}

std::span<const std::string> ShaderCache::get_dependencies(ShaderHandle handle) const
{
    std::scoped_lock lock(m_mutex);
    if (!handle.is_valid() || handle.index >= m_entries.size())
    {
        return {};
    }
    return m_entries[handle.index].dependencies;
}

std::string ShaderCache::describe(ShaderHandle handle) const
{
    std::scoped_lock lock(m_mutex);
    if (!handle.is_valid() || handle.index >= m_entries.size())
    {
        return "<invalid shader>";
    }
    ShaderKey const& key = m_entries[handle.index].key;
    return std::format("{}:{}", key.file, key.entry_point);
}

bool ShaderCache::reload_all()
{
    std::scoped_lock lock(m_mutex);

    // Re-create the sessions so we can re-load the modules if necessary.
    reset_sessions_locked();

    bool all_success = true;
    std::vector<std::pair<size_t, Entry>> copies;
    for (size_t idx = 0; idx < m_entries.size(); ++idx)
    {
        // #TODO: Check if compile necessary

        std::vector<uint32_t> new_spirv;
        std::vector<std::string> new_dependencies;

        const Entry& entry = m_entries[idx];
        if (!compile(entry.key, new_spirv, new_dependencies))
        {
            Log::error(LogCategory::RHI, "ShaderCache: failed to recompile '{}' entry '{}'", entry.key.file, entry.key.entry_point);
            all_success = false;
            continue;
        }

        Entry copy = entry;
        copy.spirv = std::move(new_spirv);
        copy.dependencies = std::move(new_dependencies);
        copies.push_back({ idx, copy});
    }

    if (!all_success)
    {
        return false;
    }

    for (auto& entry : copies)
    {
        // Flush to live list
        m_entries[entry.first] = std::move(entry.second);

        m_disk_cache.store(disk_key(m_entries[entry.first].key), m_entries[entry.first].spirv, m_entries[entry.first].dependencies);
    }
    return true;
}

std::vector<ShaderHandle> ShaderCache::reload_changed()
{
    std::scoped_lock lock(m_mutex);

    // Re-create the sessions so we can re-load the modules if necessary.
    reset_sessions_locked();

    std::vector<ShaderHandle> changed;

    for (size_t idx = 0; idx < m_entries.size(); ++idx)
    {
        // #TODO: Check if compile necessary
        std::vector<uint32_t> new_spirv;
        std::vector<std::string> new_dependencies;

        Entry& entry = m_entries[idx];

        // A disk hit only means the files match some earlier compile, not the one in memory: after undoing
        // an edit the hit is the older blob. Only skip the entry when its SPIR-V is what we already have.
        const bool disk_hit = m_disk_cache.load(disk_key(entry.key), new_spirv, new_dependencies);
        if (disk_hit && new_spirv == entry.spirv)
            continue; // No change, skip entry

        if (!disk_hit && !compile(entry.key, new_spirv, new_dependencies))
        {
            Log::error(LogCategory::RHI, "ShaderCache: failed to recompile '{}' entry '{}'", entry.key.file, entry.key.entry_point);
            continue;
        }

        entry.spirv = std::move(new_spirv);
        entry.dependencies = std::move(new_dependencies);

        // A hit is already on disk.
        if (!disk_hit)
        {
            m_disk_cache.store(disk_key(entry.key), entry.spirv, entry.dependencies);
        }

        ShaderHandle handle{ .index = static_cast<uint32_t>(idx) };
        changed.push_back(handle);
    }
    return changed;
}

static void SlangDiagnose(Slang::ComPtr<slang::IBlob> diagnosticsBlob)
{
    if (diagnosticsBlob && diagnosticsBlob->getBufferSize() > 0)
    {
        // The blob is not guaranteed to be null terminated, use the size.
        std::string_view message{ (const char*)diagnosticsBlob->getBufferPointer(), diagnosticsBlob->getBufferSize() };
        Log::error(LogCategory::Renderer, "[SLANG] {}", message);
    }
}

static void SlangReportFailure(const char* step, SlangResult result, const char* path, const char* entry_point, Slang::ComPtr<slang::IBlob> diagnosticsBlob)
{
    Log::error(LogCategory::Renderer, "[SLANG] {} failed (result 0x{:08X}) for '{}' entry '{}'", step, (uint32_t)result, path, entry_point ? entry_point : "<none>");
    SlangDiagnose(diagnosticsBlob);
}

bool ShaderCache::compile(ShaderKey const& key, std::vector<uint32_t>& out_spirv, std::vector<std::string>& out_dependencies)
{
    Stopwatch step_timer;

    // Slang requires the source text, passing only the path is not supported.
    std::ifstream file{ key.file, std::ios::binary | std::ios::ate };
    if (!file.is_open())
    {
        Log::error(LogCategory::Renderer, "[SLANG] Could not open shader file '{}'", key.file);
        return false;
    }

    std::string source;
    source.resize(static_cast<size_t>(file.tellg()));
    file.seekg(0, std::ios::beg);
    if (!file.read(source.data(), static_cast<std::streamsize>(source.size())))
    {
        Log::error(LogCategory::Renderer, "[SLANG] Could not read shader file '{}'", key.file);
        return false;
    }

    const double read_ms = step_timer.elapsed_ms();
    m_stats.read_ms += read_ms;
    step_timer.reset();

    // The session carries this shader's defines.
    slang::ISession* session = get_session_locked(key.defines);

    std::filesystem::path module_name = std::filesystem::path(key.file).stem();

    Slang::ComPtr<slang::IBlob> diagnosticsBlob;
    SlangResult source_result = 0;
    Slang::ComPtr<slang::IModule> slangModule{
        session->loadModuleFromSourceString(module_name.generic_string().data(), key.file.c_str(), source.c_str(), diagnosticsBlob.writeRef())
    };
    if (!slangModule)
    {
        SlangReportFailure("loadModuleFromSource", SLANG_FAIL, key.file.c_str(), key.entry_point.c_str(), diagnosticsBlob);
        return false;
    }
    // Warnings come through the same blob on success.
    SlangDiagnose(diagnosticsBlob);
    // Parsing and type-checking the module and everything it imports (the file read is timed above).
    const double load_ms = step_timer.elapsed_ms();
    m_stats.load_ms += load_ms;
    step_timer.reset();

    // Next attempt to read shader code blob
    Slang::ComPtr<slang::IBlob> shaderCode;
    if (!key.entry_point.empty())
    {
        // findAndCheckEntryPoint finds the function by name and checks its stage. Unlike findEntryPointByName it
        // doesn't need a [shader("...")] attribute, so plain `main` entry points work.
        Slang::ComPtr<slang::IEntryPoint> entryPoint{};
        source_result = slangModule->findAndCheckEntryPoint(key.entry_point.c_str(), key.stage, entryPoint.writeRef(), diagnosticsBlob.writeRef());
        if (SLANG_FAILED(source_result))
        {
            SlangReportFailure("findAndCheckEntryPoint", source_result, key.file.c_str(), key.entry_point.c_str(), diagnosticsBlob);
            return false;
        }

        std::array<slang::IComponentType*, 2> componentTypes{
            slangModule,
            entryPoint
        };
        Slang::ComPtr<slang::IComponentType> composedProgram{};
        source_result = session->createCompositeComponentType(componentTypes.data(), componentTypes.size(), composedProgram.writeRef(), diagnosticsBlob.writeRef());
        if (SLANG_FAILED(source_result))
        {
            SlangReportFailure("createCompositeComponentType", source_result, key.file.c_str(), key.entry_point.c_str(), diagnosticsBlob);
            return false;
        }

        Slang::ComPtr<slang::IComponentType> linkedProgram{};
        source_result = composedProgram->link(linkedProgram.writeRef(), diagnosticsBlob.writeRef());
        if (SLANG_FAILED(source_result))
        {
            SlangReportFailure("link", source_result, key.file.c_str(), key.entry_point.c_str(), diagnosticsBlob);
            return false;
        }

        const double link_ms = step_timer.elapsed_ms();
        step_timer.reset();

        source_result = linkedProgram->getEntryPointCode(0, 0, shaderCode.writeRef(), diagnosticsBlob.writeRef());
        if (SLANG_FAILED(source_result))
        {
            SlangReportFailure("getEntryPointCode", source_result, key.file.c_str(), key.entry_point.c_str(), diagnosticsBlob);
            return false;
        }
        // SPIR-V generation happens here, so this is usually the biggest step.
        const double codegen_ms = step_timer.elapsed_ms();
        m_stats.link_ms += link_ms;
        m_stats.codegen_ms += codegen_ms;
        Log::verbose(LogCategory::RHI, "[SLANG] {} '{}': read {:.2f} ms, load {:.2f} ms, link {:.2f} ms, codegen {:.2f} ms, total {:.2f} ms",
            key.file, key.entry_point, read_ms, load_ms, link_ms, codegen_ms, read_ms + load_ms + link_ms + codegen_ms);

    }
    else
    {
        slangModule->getTargetCode(0, shaderCode.writeRef());

        //slang::ProgramLayout* layout = slangModule->getLayout(0, diagnosticsBlob.writeRef());
        SlangDiagnose(diagnosticsBlob);
        const double codegen_ms = step_timer.elapsed_ms();
        m_stats.codegen_ms += codegen_ms;
        Log::verbose(LogCategory::RHI, "[SLANG] {} (whole module): read {:.2f} ms, load {:.2f} ms, codegen {:.2f} ms, total {:.2f} ms",
            key.file, read_ms, load_ms, codegen_ms, read_ms + load_ms + codegen_ms);

    }

    uint32_t dep_file_count = slangModule->getDependencyFileCount();
    for (uint32_t i = 0; i < dep_file_count; ++i)
    {
        const char* dep_file_path = slangModule->getDependencyFilePath(i);
        out_dependencies.push_back(dep_file_path);
    }

    // copy shader code to output, this is read from the correct entry point at this point
    out_spirv.resize(shaderCode->getBufferSize() / sizeof(uint32_t));
    memcpy(out_spirv.data(), shaderCode->getBufferPointer(), shaderCode->getBufferSize());

    return true;
}

} // namespace gfx
