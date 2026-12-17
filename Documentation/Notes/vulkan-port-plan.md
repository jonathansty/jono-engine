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
| M8 | Cleanup: delete leftover D3D references, update `README`/`building.md` (Vulkan SDK requirement), merge `vulkan-port` | wip (cleanup done 2026-12-12; Editor boot stderr + CI run + merge left) |

## 3. Cost & risks
- **Cold-start re-reading:** Name exact files/line ranges in worker briefs; instruct `research` to verify RHI/descriptor edge cases in one pass.
- **Build concurrency:** Single tree; parallel workers never build.
- **Blockers/risks:**
  - B1–B3, B7, B9: resolved in S0–S3 (upload queue for enkiTS loaders, C++latest, optional `descriptor_heap`, Slang `vk::location`/`vk::binding`, `gfx::ImGuiRenderer`).
  - B4: Negative viewport height + CW front face (`RenderContext::set_viewport`), depth [0,1] (currently standard-Z `reverse_z = false`).
  - B5: MSAA depth shared by outline mask + resolve (dynamic-rendering depth resolve or non-MSAA depth copy).
  - B6: DXGI waitable swapchain latency tuning replaced by present mode + `swapchain_maintenance1`.
  - B8: Editor published-SRV handoff uses `ImGuiRenderer::register_texture` / `unregister_texture`.

## 4. Current status (2026-12-16)
- **Git:** Branch `vulkan-port` pushed at `4090630` (merge of `origin/main` 5066817: every conflict went to the port side, tree identical to `2dcfe54`, so the PR into main is conflict-free). S0–M7 in `9f0de0d`; M8 cleanup `d668a68`, vertex streams `3648a66`, Tracy GPU zones `2445dcd`, owner shader hot-reload `17590bb`, owner light orientation `bb3de3e`. `stash@{0}` = owner's scene-document WIP. Commit only when asked.
- **M8 cleanup done:** CI installs the Vulkan SDK (`jakoch/install-vulkan-sdk-action@v1`, 1.4.363.1, + `workflow_dispatch` so it can run on the branch); dropped `WindowsCodecs`/`dxguid`; removed dead `Bitmap.h` D2D/WIC decl; D3D wording stripped from comments in `Source/Graphics`, `Source/Engine/graphics` and stale port-history comments elsewhere (`Source/RHI` left as vendored); `.clang-format-ignore` now skips `*.slang`; README/building.md (Vulkan SDK + Slang)/Profiling.md (no Tracy GPU zones yet)/CONVENTIONS.md/CLAUDE.md updated; `EngineTests/math.tests.cpp` off DirectXMath (the 4 tests of deleted `hlslpp_helpers::XM*` interop removed).
- **Vertex streams (committed `3648a66`):** model vertices split into two GPU buffers: binding 0 = `ModelVertexPosition` (stride 12), binding 1 = `ModelVertexAttributes` (stride 156). `PipelineCache::apply_vertex_layout` declares only the bindings a layout reads, so depth-only pipelines (Z-prepass, CSM) bind just positions. This fixed the "attribute not consumed" validation warnings. `PipelineKey::vertex_layout` = the VS's reflected inputs (not the mesh's), and the renderer binds only the streams that layout overlaps, so a depth VS that reads UV0 gets the attribute stream automatically.
- **Tracy GPU zones (owner, committed `2445dcd`):** `collect_tracy_zones` in `graphics/Perf.cpp` is done. Not yet checked in a live Tracy capture.
- **Gates (2026-12-16):** `BuildAll` Debug+Release 0 errors (36 warnings solution-wide, unchanged); `ShaderCheck` 16/16; `BootTest Editor Debug 10`, `Editor Release 10`, `SceneViewer Release 5` all OK with 0 stderr.
- **CI (2026-12-17):** PR #11. Fixed: SDK glm/vma components, VS 2026-only runner (Bootstrap without `-G`, fail-fast), assimp lib name lookup; dependency builds cached per config; gltf-samples not fetched. Latest run (`9ed5643`) pending.
- **Next:** get CI green → re-enable the Vulkan SDK cache → merge into `main` only when the owner asks.
- **Open items:** `EngineCfg::use_d3d` / `RenderFrame::use_d3d` / `"UseD3D"` cfg key (now means "render 3D") want renaming; `Font.cpp` still calls `get_dwrite_factory()` (always nullptr; 2D text unported); `ThumbnailCache::decode_and_upload` stub; `GameEngine::get_imgui_texture_id` lacks unregister caller; `ImGuiRenderer` static font atlas; `EngineCfg` `"MSAA"` vs `MSAAMode` key mismatch.
