# Vulkan port (D3D11 → how-to-vulkan RHI): plan

Goal: replace the D3D11 backend with the `gfx` RHI from `github.com/jonathansty/how-to-vulkan`. The RHI is copied in as a self-contained module so it can later move to its own repo.
Status legend: `todo` / `wip` / `done` / `blocked`.

## 0. Ground rules
- **The break (S3):** big-bang on branch `vulkan-port`. D3D11 removed; every milestone boots with empty stderr.
- Unfinished passes stay **stubbed/disabled** (`g_enable_<pass>` = false) until their milestone.
- Workers edit only their assigned disjoint files and **never** run builds in parallel. The coordinator runs one batched gate after the wave and routes any errors back to the owning worker.
- Follow `Documentation/CONVENTIONS.md`. Never run `Format.cmd -Fix` on files you didn't change.

## 1. Decisions
| # | Decision | Status |
|---|---|---|
| D1 | **Big-bang**: no side-by-side backend. | owner-confirmed |
| D2 | **Explicit passes**: `Renderer` rewritten around `ICommandBuffer` render passes + `ImageStateTracker`. | owner-confirmed |
| D3 | Engine code uses `gfx` directly (`gfx::ImageHandle`, `gfx::BufferHandle`, ...). `Source/Graphics/DX11` removed. | follows from D1 |
| D4 | ImGui: `Source/RHI/imgui/imgui_renderer.*` (dynamic rendering, imgui 1.89, push descriptors). | owner-confirmed (B9a) |
| D5 | Binding model: push descriptors, set 0, D3D slot map (CB b0-3→0-3, SRV t0-15→4-19, UAV u0-3→20-23, sampler s0-3→24-27). | recommended |
| D6 | RHI lives in `Source/RHI/`: its own premake StaticLib, namespace `gfx`, never includes `Source/core`. | recommended |
| D7 | Engine uses `cppdialect "C++latest"`. | follows from D3 |

## 2. Milestones
Completed S0–S2 and S3 M1–M2 (T0.1–T0.5, T1.1–T1.9, T2.1–T2.5, T3.0–T3.13) are archived in [vulkan-port-archive.md](vulkan-port-archive.md).

| Milestone | Content | Status |
|---|---|---|
| M3 | Z-prepass + opaque (materials, textures, error shader, sRGB, reverse-Z), tonemap to SDR | done |
| M4 | Forward+ compute + lights (UAV→SRV barriers) | done |
| M5 | CSM shadows (depth-only layer passes, depth bias, double-sided raster) | done |
| M6 | MSAA resolve, ObjectId drawing pass + picking readback ring, selection outline (JFA) | done |
| M7 | Debug draw `LineBatch` (replaces DirectXTK), dead `FEATURE_2D`/`FEATURE_D2D` removal, `Perf` timestamps & debug labels | done |
| M8 | Cleanup: delete leftover D3D references, update `README`/`building.md` (Vulkan SDK requirement), merge `vulkan-port` | todo |

## 3. Cost & risks
- **Cold-start re-reading:** Name exact files/line ranges in worker briefs; instruct `research` to verify RHI/descriptor edge cases in one pass.
- **Build concurrency:** Single tree; parallel workers never build.
- **Blockers/risks:**
  - B1–B3, B7, B9: resolved in S0–S3 (upload queue for enkiTS loaders, C++latest, optional `descriptor_heap`, Slang `vk::location`/`vk::binding`, `gfx::ImGuiRenderer`).
  - B4: Negative viewport height + CW front face (`RenderContext::set_viewport`), depth [0,1] (currently standard-Z `reverse_z = false`).
  - B5: MSAA depth shared by outline mask + resolve (dynamic-rendering depth resolve or non-MSAA depth copy).
  - B6: DXGI waitable swapchain latency tuning replaced by present mode + `swapchain_maintenance1`.
  - B8: Editor published-SRV handoff uses `ImGuiRenderer::register_texture` / `unregister_texture`.

## 4. Current status (2026-12-11)
- **Git:** Branch `vulkan-port` (fallback D3D11 commit `adddb65`, `stash@{0}` holds owner's scene-document WIP). Commit only when asked.
- **M7 done:** Fixed RHI debug labels (`GFX_ENABLE_DEBUG_LABELS` enabled in all builds, `insert_debug_label` added, `m_debug_label_depth` balance asserts, `std::string` null-termination fix in `push_debug_label`/`set_debug_name`); wired `Perf` GPU timestamps + `ScopedGPUEvent` + `GPU_MARKER` (`Perf::end_frame` before `device.end_frame()`, `wait_idle()` in `Perf::shutdown()`); implemented `Debug::LineBatch` + `DebugLine.{vx,px}.slang` + `Renderer::draw_debug_pass` (`LineBatch::release(FrameResources&)` via `defer_release`); deleted dead `FEATURE_2D`/`FEATURE_D2D` files and code (`premake5.exe vs2026` regenerated).
- **Gates passed:** `BuildTarget Editor Debug` (0 errors, 2 warnings), `BuildTarget SceneViewer Debug` (0 errors, 0 warnings), `ShaderCheck.cmd` (16/16), `BootTest Editor Debug 10` (exit 0, 0 stderr), `BootTest SceneViewer Debug 5` (exit 0, 0 stderr).
- **Next:** **M8** (Cleanup: delete leftover D3D references, update `README`/`building.md` for Vulkan SDK requirement, merge `vulkan-port`).
- **Open items:** `GameEngine::get_imgui_texture_id` lacks unregister caller (`ThumbnailCache`); pre-existing `RendererDebug.cpp` `if (ImGui::Begin(...), m_is_open)` comma-operator bug; `WindowsCodecs` still in `dependencies.lua`; `EngineTests/math.tests.cpp` still references `DirectXMath.h` (`--with-tests` only); `ImGuiRenderer` uses static font atlas.
