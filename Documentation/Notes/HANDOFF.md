# Session hand-off

> **Protocol (read first).** This file passes context from one session to the next.
> 1. Read it at the start of the session, and read the files it points to.
> 2. Then **clear it**: replace the contents with only this protocol block and a line saying "Picked up <date>, in progress".
> 3. At the end of the session (or before the context runs out), **rewrite it** with the same sections for the next session.
> Keep it short: point to files rather than copying them.

## Current state
- **Branch:** `vulkan-port` (uncommitted S3 changes; fallback D3D11 commit is `adddb65`; `stash@{0}` holds owner's scene-document WIP).
- **Progress:** S0–S2 done; S3 Wave 1–3, **M1**, **T3.11**, **M2**, **M3**, **M4**, **M5**, **M6**, and **M7** complete.
- **Verified (2026-12-11):**
  - `Tools\BuildTarget.cmd Editor Debug` — 0 errors, 2 warnings.
  - `Tools\BuildTarget.cmd SceneViewer Debug` — 0 errors, 0 warnings.
  - `Tools\ShaderCheck.cmd` — 16/16 Slang shaders passed.
  - `Tools\BootTest.cmd Editor Debug 10` and `Tools\BootTest.cmd SceneViewer Debug 5` — exited 0, 0 stderr (Vulkan 1.4 validation active, clean shutdown).

## Key files
- Plan & checklist: `Documentation/Notes/vulkan-port-plan.md`
- Conventions: `Documentation/CONVENTIONS.md`
- RHI design headers: `Source/Graphics/{GpuDevice,RenderContext,FrameResources,ImageStateTracker,DescriptorBindings,PipelineCache}.h`
- Next edit targets (M8): leftover D3D references (`dependencies.lua`, `Source/`, `README.md`, `Documentation/building.md`), `EngineTests/math.tests.cpp`.

## Next
- **M8:** Cleanup — delete leftover D3D references, update `README`/`building.md` (Vulkan SDK requirement), verify Release/Debug builds and `ShaderCheck`/`BootTest`, and prepare/merge `vulkan-port`.

## Workflow (lean coordinator)
- Main session stays lean (<150k context): delegate exploration (`research`) and disjoint edits (`flash` workers); do not read whole large files in Main.
- One vertical slice (or one large task if a slice has multiple big tasks) per session -> verify build + boot -> update this file + plan -> stop for `/clear` or a new session.

## Open notes
- Visual check / lighting investigation (2026-12-11):
  - `SceneViewer` (`main.cpp` passes `""`), `Resources/Scenes/helmet.scene`, and `EditorHost::new_scene` create no directional light, leaving `Lighting.slang` at ambient-only (`0.02`); `Editor` (`default.scene`) gets an implicit `"Sun"` via legacy fallback in `SceneManager.cpp`.
  - `Framework::LightComponent` (`CoreComponents.cpp`): directional `look_at(pos, (0,0,0), c_up)` produces `NaN` when attached at `(0,0,0)`, and `LightComponent::update` does not sync `TypeInspector` edits (`color`, `intensity`, `range`, `light_type`, `casts_shadow`) to `RenderWorldLight`.
- `ForwardPlus_Cull.cs.slang`: light frustum and depth range checks remain conservative (`#TODO` as in D3D11).
- `EngineCfg.cpp:15` binds `"MSAA"` while `Resources/Config/Engine.cfg:2` has `MSAAMode: 2` (leaves `m_msaa == MSAAMode::Off` unless `"MSAA"` is used); MSAA depth resolve + color/outline resolve are wired for `m_sample_count > 1`.
- `GameEngine::get_imgui_texture_id` registers textures without an unregister caller yet (`ThumbnailCache` / M2–M3).
- `RendererDebug.cpp` (`render_debug_tool()`) has a pre-existing comma-operator bug in `if (ImGui::Begin(...), m_is_open)`.
- `EngineTests/math.tests.cpp` still uses `DirectXMath.h` (`--with-tests` only).
