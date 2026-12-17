#pragma once

#include "rhi.h"

namespace gfx
{

// Tracks every pipeline the RHI creates, with the desc it was built from, so shader reloads can rebuild
// pipelines in place (docs/pipelines.md, 1a/1b). The PipelineHandle stays the same; the RHI swaps what's
// inside it (RHI::recreate_pipeline). API-neutral: no Vulkan types.
//
// The registry holds a strong reference to each pipeline, so RHI::destroy(PipelineHandle) must unregister it.
class PipelineRegistry
{
public:
    // The program's one registry. init() at engine startup, deinit() before the RHI shuts down.
    static PipelineRegistry& get();

    void init();
    void deinit();

    // Called by RHI::create_pipeline for every pipeline, including ones that failed to build (a reload
    // can fix those). Stores a copy of desc; its ShaderHandles say which shaders the pipeline uses.
    void register_pipeline(PipelineHandle const& pipeline, PipelineDesc const& desc);

    // Called by RHI::destroy(PipelineHandle).
    void unregister_pipeline(PipelineHandle const& pipeline);

    // Rebuild in place from the stored descs and the ShaderCache's current SPIR-V.
    // The caller makes sure the GPU no longer uses the old pipelines (reload step 1: wait for idle).
    // Returns false if any pipeline failed to rebuild; those keep their old pipeline.
    bool rebuild_all();
    bool rebuild(std::span<const ShaderHandle> changed_shaders);

    size_t get_count() const { return m_entries.size(); }

private:
    struct Entry
    {
        PipelineHandle pipeline;
        PipelineDesc desc;
    };

    // True if desc uses any of the given shaders (vs, ps or cs).
    static bool uses_any(PipelineDesc const& desc, std::span<const ShaderHandle> shaders);

    // A handful of pipelines, so lookups just scan this list.
    std::vector<Entry> m_entries;
};

} // namespace gfx
