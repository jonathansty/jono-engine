# Vulkan port (D3D11 → how-to-vulkan RHI): plan

Goal: replace the D3D11 backend with the `gfx` RHI from `github.com/jonathansty/how-to-vulkan`. The RHI is copied in as a self-contained module so it can later move to its own repo.
Mode: **Hands-off** (owner request). The main session orchestrates. Subagents (cheaper models) implement the tasks below.
Status legend: `todo` / `wip` / `done` / `blocked`.

## 0. Ground rules
- **Pre-break slices (S0–S2):** gate = `Tools/BuildAndBoot.cmd Editor Debug 10` passes on D3D11, and rendering looks unchanged (owner eyeball).
- **The break (S3):** big-bang on branch `vulkan-port`. D3D11 is removed in one step. Gate milestones inside S3:
  - M1: the solution compiles.
  - M2: the editor boots with clear + ImGui.
  - From M2 on: every milestone boots again.
- Unfinished passes stay **stubbed/disabled** (`g_enable_<pass>` = false) until their milestone.
- Agents edit only the files listed in their task. If they need another file, they stop and report back.
- An agent running alone may build its own target (`Tools/BuildTarget.cmd <Target>`). Agents running in parallel make their edits **without building**. The orchestrator waits for all of them, runs one build, and sends any errors back to the agent that owns the failing file. The orchestrator also runs the slice gates.
- Follow `Documentation/CONVENTIONS.md`. Never run `Format.cmd -Fix` on files you didn't change.

## 1. Decisions
| # | Decision | Status |
|---|---|---|
| D1 | **Big-bang**: no side-by-side backend. The window during which the engine doesn't work is kept short by doing all RHI/shader work before the break, then stub-first in S3. | owner-confirmed |
| D2 | **Explicit passes**: `Renderer` is rewritten around `ICommandBuffer` render passes with explicit barriers (a small per-image layout tracker helper). No D3D11-style immediate-context emulation. | owner-confirmed |
| D3 | Engine code uses the RHI directly (`gfx::ImageHandle`, `gfx::BufferHandle`, ...). `GraphicsResourceHandle`, `RenderInterface`/`RenderContext` typedefs and `Source/Graphics/DX11` are removed. | follows from D1 |
| D4 | ImGui: official `imgui_impl_vulkan` (dynamic rendering). Editor viewport via `ImGui_ImplVulkan_AddTexture`. | recommended |
| D5 | Binding model: push descriptors, set 0, D3D slot map (CB b0-3→0-3, SRV t0-15→4-19, UAV u0-3→20-23, sampler s0-3→24-27). Bindless is a follow-up. | recommended |
| D6 | RHI lives in `Source/RHI/`: its own premake StaticLib, namespace `gfx`, never includes `Source/core`. | recommended |
| D7 | The engine moves to `cppdialect "C++latest"` (RHI headers need C++23). | follows from D3 |

## 2. Slices

### S0: Groundwork (D3D11 untouched)
Gate: D3D11 build boots. The `RHI` project compiles.

| ID | Task | Model | Files | Depends | Status |
|---|---|---|---|---|---|
| T0.1 | Copy `how-to-vulkan/src/gfx/**` + `core_log.h`, `core_assert.h`, `core_helpers.h`, `core/containers/array_proxy.h`, `core/hash.h` into `Source/RHI/`. Move the helpers into `Source/RHI/rhi_core/` (namespace `gfx::core`). Drop `texture_manager*`, `rhi_texture_manager*`, `stb_image.h`. | haiku | `Source/RHI/**` (new) | – | done (helpers in `gfx::core`, aliased back into `gfx`) |
| T0.2 | Remove SFML: `sf::WindowBase` → `struct NativeWindow { void* sdl_window; }`, surface via `SDL_Vulkan_CreateSurface`. `sf::FileInputStream` → `std::ifstream`. | sonnet | `Source/RHI/**` | T0.1 | done |
| T0.3 | premake `RHI` StaticLib (C++latest, `$(VULKAN_SDK)/Include`, links `vulkan-1`, `slang`). `rhi_vma.cpp` with `VMA_IMPLEMENTATION`. Not linked by the engine yet. | sonnet | `premake5.lua`, `dependencies.lua`, `Source/RHI/rhi_vma.cpp` | T0.1 | done (needs `slang.dll` next to exes later) |
| T0.4 | Split `vk_rhi.cpp` into `vk_rhi_device.cpp`, `vk_rhi_resources.cpp`, `vk_rhi_pipelines.cpp`, `vk_rhi_frame.cpp` (pure move). Lets S1 tasks run in parallel. | haiku | `Source/RHI/vulkan/*` | T0.2 | done (`vk_rhi_internal.h` holds `create_resource<T>`) |
| T0.5 | `Tools/ShaderCheck.cmd`: `slangc` over every engine shader entry point → SPIR-V, prints errors only. | haiku | `Tools/ShaderCheck.cmd` (new) | – | done (18 entries; slangc exits 0 on errors, so the script greps the log) |

### S1: RHI extensions + smoke app (D3D11 untouched; parallel tasks after T0.4)
Gate: D3D11 build boots. `RhiSmoke` runs 10 s with validation layers and no stderr output.

| ID | Task | Model | Files | Depends | Status |
|---|---|---|---|---|---|
| T1.1 | Device: validation output → stderr. `descriptor_heap`/`untyped_pointers` optional. Fall back to any GPU if no discrete GPU. Enable push descriptors. | sonnet | `vk_rhi_device.cpp` | T0.4 | done |
| T1.2 | Resources: formats R32Uint, R8G8Unorm, R16G16Uint, R32Sfloat, R16Unorm/D16, D32Sfloat (+ existing). Array layers + per-layer/mip views, MSAA samples, `VulkanBufferRHI` destructor, `RHI::upload(buffer)`, CPU-visible readback buffers. | sonnet | `vk_rhi_resources.cpp`, `rhi.h`, `gfx_types.h`, `gfx_flags.h` | T0.4 | done |
| T1.3 | Passes: N colour attachments, depth-only, per-attachment load op + clear value, resolve attachments, layer selection. Remove the hardcoded clear colour. Index type param (u16/u32). | sonnet | `vk_command_buffer.*`, `rhi.h` | T0.4 | done |
| T1.4 | Pipelines: depth compare op, depth write, depth bias, cull mode, front face, blend presets + write masks, topology, sample count, multiple vertex bindings, push-descriptor set layout built from reflection (T1.6). | sonnet | `vk_rhi_pipelines.cpp`, `rhi.h` | T0.4 | done |
| T1.5 | Transfer/query: image→image copy, image→buffer copy, buffer map for readback, timestamp query pool. | sonnet | `vk_command_buffer.*` (separate section from T1.3: T1.3 goes first), `vk_rhi_resources.cpp` | T1.3 | done |
| T1.6 | `spirv_reflect_lite.*`: descriptor bindings/types + vertex input locations from SPIR-V words (`spirv.hpp` from SDK). | sonnet | `Source/RHI/spirv_reflect_lite.*` (new) | T0.1 | done |
| T1.7 | RHI `ShaderCache`: key = file + entry + stage + defines; thread-safe (mutex); `findAndCheckEntryPoint`. | haiku | `Source/RHI/shader_cache.*` | T0.2 | done |
| T1.8 | `Source/tools/RhiSmoke/`: SDL window → RHI → swapchain clear → ImGui demo window via `imgui_impl_vulkan` → resize → clean shutdown. Exercises T1.1–T1.4. | sonnet | `Source/tools/RhiSmoke/**`, `premake5.lua` | T0.3, T1.1, T1.3 | done (no ImGui: External/imgui lacks imgui_impl_vulkan/sdl2, see B9; 120 frames, exit 0, empty stderr) |
| T1.9 | Port `how-to-vulkan/src/renderer/imgui_renderer.*` to `Source/RHI/imgui/`, adapted to imgui 1.89 and push descriptors. Add the ImGui demo window to RhiSmoke. | sonnet | `Source/RHI/imgui/**`, `Source/tools/RhiSmoke/**`, `premake5.lua` (RhiSmoke/RHI only) | T1.8 | done (RhiSmoke: triangle + ImGui demo, 120 frames, exit 0, empty stderr; static font atlas) |

### S2: Shaders compile with FXC and Slang (parallel with S0/S1)
Gate: D3D11 build boots and **renders identically** (owner eyeball: sponza, helmet). `ShaderCheck.cmd` passes.

| ID | Task | Model | Files | Depends | Status |
|---|---|---|---|---|---|
| T2.1 | Binding macros: `BIND_CB/SRV/UAV/SAMPLER(slot)` placed **before** declarations, emitting `[[vk::binding(slot+offset,0)]]` under `__SLANG__` (offsets per D5) and nothing otherwise. The existing `: register()` suffix macros expand to nothing under `__SLANG__`. Use two-level expansion so slot names expand before pasting (today `register(b##x)` with a named slot pastes `bBuffer_Global`). | sonnet | `shaders/Common.hlsl`, `shaders/CommonShared.h` | – | done (`*_SLOT` macros now include the `:` and live in `CommonShared.h`; FXC /Fc identical) |
| T2.2 | Apply the T2.1 macros to every resource declaration (mechanical). | haiku | `Source/Engine/shaders/**` | T2.1 | done |
| T2.3 | VS input: `SV_Position` → `POSITION`, `[[vk::location(N)]]` with N = `VertexLayoutFlags` bit index (Pos 0, Normal 1, Tangent0-3 2-5, UV0-3 6-9, Colour0-3 10-13). `g_ScreenPosition = vsOut.position.xy`. `Shader.cpp` semantic matching accepts `POSITION`. Also check `Common.hlsl:25` `#if VS_COMPILE`, which nothing appears to define (verify against Shader.cpp's define list). | sonnet | `Common.hlsl`, `Default2D.vx.hlsl`, `graphics/Shader.cpp` | T2.1 | done |
| T2.4 | `unsigned int` → `uint` in shared headers (C++ side: provide `uint` in `CommonShared.h` under `#ifdef __cplusplus`). Fix the float→uint warnings in `ForwardPlus.hlsl`. | haiku | `CommonShared.h`, `ForwardPlus.hlsl` | – | done |
| T2.3a | Shader-only Slang fixes found by T2.2: float4→float2 narrowing (`Common.hlsl:127`, `Default2D.px:9`), `Lighting.hlsl:168` mismatch, `Lighting.hlsl:173` duplicate `i`, `ForwardPlus_Cull` groupshared initializer. | sonnet (resumed T2.2 agent) | `Source/Engine/shaders/**` | T2.2 | done (also float4→float3 in Lighting/DebugPass, dp4→dp3 with w=0 verified; removed racy unconditional groupshared store) |
| T2.5 | `Buffer<uint>`/`RWBuffer<uint>` → `StructuredBuffer<uint>`/`RWStructuredBuffer<uint>`. On D3D, create those F+ buffers with structured (stride 4) SRV/UAV. | sonnet | `CommonScene.hlsl`, `ForwardPlus_Cull.hlsl`, `graphics/StructuredBuffer.cpp`, `Renderer.cpp` (F+ buffer creation only) | T2.1 | done |

### S3: The break (branch `vulkan-port`)
The orchestrator writes the design tasks (Tx.0). Cheaper models implement against them.

**M1: compiles (no rendering).** Agents work on disjoint files and may leave pass bodies empty with `// ported in M<n>`.
| ID | Task | Model | Files | Depends |
|---|---|---|---|---|
| T3.0 | **Orchestrator design**: `Source/Graphics/GraphicsDevice.h` owns `gfx::RHI` + swapchain. `ImageStateTracker` (layout per image + `transition()` helper). `FrameResources` (per-frame CB ring, deferred release queue, upload queue). Pass skeleton for `Renderer` (one function per pass, taking `gfx::ICommandBuffer&`). Sampler/blend/depth/raster presets as `gfx` pipeline state structs. | opus | headers only | S1, S2 | done: `Source/Graphics/{GpuDevice,RenderContext,ImageStateTracker,FrameResources,DescriptorBindings,PipelineCache}.h` |
| T3.1 | premake: engine links RHI, C++latest everywhere, remove DirectXTK/d3d11/d3dcompiler/dxgi/d2d libs + `FEATURE_D2D`. Delete `Source/Graphics/DX11`, `GraphicsResourceHandle`, `RenderInterface.h`. | haiku | `premake5.lua`, `dependencies.lua`, deletions | T3.0 |
| T3.2 | Upload queue + deferred release + CB ring implementation (thread-safe: loaders call from enkiTS threads). | sonnet | `Source/Graphics/FrameResources.*` | T3.0 |
| T3.3 | `Texture`/`TextureHandle` on `gfx::ImageHandle` + upload queue. | haiku | `core/TextureResource.*` | T3.2 |
| T3.4 | `ConstantBuffer` (ring-allocated), `GPUByteBuffer`/`GPUStructuredBuffer` on `gfx::BufferHandle`. | haiku | `graphics/ConstantBuffer.*`, `StructuredBuffer.*`, `GPUBuffer.h` | T3.2 |
| T3.5 | `Shader`/`ShaderCache`/`ShaderCompiler` → RHI `ShaderCache` (Slang). `VertexLayoutFlags` derived from the reflected vertex input **locations** (T1.6), not semantic strings; this removes the `"UV"` vs `TEXCOORD` mismatch. Engine `ShaderCache` mutex (**existing race**: shaders are created from loader threads). | sonnet | `graphics/Shader.*`, `ShaderCache.*`, `ShaderCompiler.*` | T3.0 |
| T3.6 | `ModelResource` + `Material`: VB/IB via upload queue, u32 indices. `Material::apply` → fills a draw's pipeline key + bindings. Fix the **existing bug**: the material CB is bound via `set_shader_resources`. | sonnet | `core/ModelResource.*`, `core/Material.*` | T3.3–T3.5 |
| T3.7 | `Graphics.cpp` presets → `gfx` state structs + samplers. | haiku | `graphics/Graphics.*` | T3.0 |
| T3.8 | `GraphicsThread` + `GameEngine` + `EngineWindow`: RHI init from SDL window, swapchain acquire/present/resize, frame begin/end, vsync/present mode. | sonnet | `graphics/GraphicsThread.*`, `GameEngine.*`, `EngineWindow.*`, `EngineCfg.h` | T3.0 |
| T3.9 | `Renderer` compile pass: all targets created as `gfx` images (HDR MSAA, SDR, depth, shadow array + layer views, picking, outline/JFA). Every pass body stubbed. | sonnet | `graphics/Renderer.*` | T3.0, T3.4 |
| T3.10 | Stub out `Debug`/`RendererDebug` DirectXTK draw, `Perf` GPU queries, 2D context D2D, `ShaderTypes.h` DirectXMath, `Editor/ThumbnailCache.cpp`. They compile but do nothing. | haiku | listed files | T3.1 |
| T3.12 | **Convert the HLSL shaders to Slang** (owner request). Must be done before M3. Shader files only, so it runs in parallel with the M1 tasks.<br>• `*.hlsl` → `*.slang`, keeping the stage suffix (`Name.px.slang`, `Name.vx.slang`, `Name.cs.slang`). Update `Documentation/CONVENTIONS.md`.<br>• Explicit entry points: `[shader("vertex")]`, `[shader("pixel")]`, `[shader("compute")]` + `[numthreads]`, so the cache no longer needs a stage passed in.<br>• Shared shader-only code (`Common`, `CommonScene`, `Lighting`, `ForwardPlus`, `Shadows`, `Outline`) → Slang `module`s + `import`. `CommonShared.h` stays an `#include`, because C++ shares it.<br>• Bindings: drop the dual `BIND_*`/`*_SLOT` macros and use `[[vk::binding(n, 0)]]` directly from the D5 slot map. Remove the FXC-only paths.<br>• Vertex input: `[[vk::location(N)]]` with N = `VertexLayoutFlags` bit. Semantic names no longer matter (T3.5 reflects locations).<br>• Material permutations (`_USE_UV0`, `_USE_TANGENTS`, `LIGHTING_MODEL`) stay preprocessor defines for now. Slang interfaces/generics are a follow-up.<br>• `Tools/ShaderCheck.cmd`: new file list, stdin made non-interactive, and the `DebugPass`/`OpaquePass` template entries dropped. | sonnet | `Source/Engine/shaders/**`, `Tools/ShaderCheck.cmd`, `CONVENTIONS.md` (shader naming row) | T3.0 (D5 frozen) |
| T3.13 | RHI: `IRHIPipeline::get_push_descriptor_binding_mask()` (u64, bit per set-0 binding, from the reflection already done in `create_layouts`), so `DescriptorBindings::flush` pushes only bindings the layout has. Also check that `gfx::BlendPreset::Alpha` uses ONE/ZERO for the alpha channel (D3D `AlphaBlend` parity, see `PipelineCache.h`). | haiku | `rhi.h`, `vk_rhi_pipelines.cpp`, `vk_rhi_types.h` | T3.0 |

**M2: boots (clear + ImGui + editor viewport shows the clear colour).**
| T3.11 | ImGui via `imgui_impl_vulkan` + editor viewport texture. | sonnet | `GraphicsThread.cpp`, `Editor/EditorHost.cpp` (viewport image only) | M1 |

**M3+: passes, one milestone each, each boots.** Tasks are refined when the milestone starts.
| Milestone | Content | Model |
|---|---|---|
| M3 | Z-prepass + opaque (materials, textures, error shader, sRGB, reverse-Z), tonemap to SDR | sonnet |
| M4 | Forward+ compute + lights (UAV→SRV barriers) | sonnet |
| M5 | CSM shadows (depth-only layer passes, depth bias, double-sided raster) | sonnet |
| M6 | MSAA resolve, picking readback ring, selection outline (JFA) | sonnet |
| M7 | Debug draw `LineBatch` (replaces DirectXTK), 2D triangle-fan fill (replaces D2D; note `FEATURE_2D` is never defined, so 2D never reached the GPU before: **existing bug**, decide fix vs delete), `Perf` timestamps | sonnet |
| M8 | Cleanup: delete leftover D3D references, update `README`/`building.md` (Vulkan SDK requirement), merge `vulkan-port` | haiku |

## 3. Parallelisation map
```
S0: T0.1 → {T0.2, T0.3} → T0.4                       T0.5 ∥
S2: T2.1 → {T2.2, T2.3, T2.5} ;  T2.4 ∥               (all ∥ S0)
S1: after T0.4: {T1.1, T1.2, T1.3, T1.4, T1.6, T1.7} ∥ ; T1.5 after T1.3 ; T1.8 last
S3: T3.0 → {T3.1, T3.2, T3.5, T3.7, T3.8} ∥ → {T3.3, T3.4, T3.10} → {T3.6, T3.9} → M1 gate → T3.11 → M2 …
    T3.12 (Slang conversion) ∥ from T3.0 onward; must land before M3
```
At most about 4 agents at once, on disjoint files. The orchestrator serialises gate builds.

## 4. Cost: inefficiencies to watch
1. **Cold-start re-reading.** Briefs name exact files/functions and point at this table row, so big files (`Renderer.cpp`, `vk_rhi.cpp`) aren't read whole by every agent. T0.4 exists mainly for this reason.
2. **Build concurrency.** One tree, so MSBuild/PCH outputs collide. Worktrees would each need `Bootstrap.cmd` (assimp/fmt/box2d CMake builds), which is too expensive. Agents running in parallel don't build. The orchestrator builds once after the wave and routes errors back. Observed in S1: T1.2's build failed on T1.4's half-added pure virtual.
3. **Runtime-only shader errors.** Shaders compile at boot. `ShaderCheck.cmd` catches them offline in seconds.
4. **Big-bang M1 window.** Between T3.1 and M1 nothing compiles, so agents can't self-verify against the engine build. Mitigation: T3.0 headers are written first and compile standalone. Agents compile their own TU with `BuildTarget.cmd Engine` and ignore errors in other agents' files. **Expect the M1 integration to need an orchestrator fix-up pass.** This is the most expensive part of the plan.
5. **"Nothing broken" isn't machine-checked.** BootTest only catches crashes and stderr output. Visual parity needs the owner's eyes per gate (about 1 minute).
6. **Hands-off on owner-zone code.** The learning value comes from reviewing diffs. The ones most worth reading: T3.0 (pass + barrier design) and M3 (the first real pass).

## 5. Blockers / risks
| # | Risk | Mitigation |
|---|---|---|
| B1 | The RHI isn't thread-safe (`acquire_command_buffer` asserts a single current CB). Loaders create GPU resources on enkiTS threads. | Upload queue (T3.2): loaders create resources + staging. Copies are recorded on the graphics thread at frame start. |
| B2 | C++23 needed engine-wide (D7). clang-cl + MS STL should cope; Linux/libstdc++ needs GCC 14 / Clang 18+. | Verify in T3.1. |
| B3 | `VK_EXT_descriptor_heap`/`untyped_pointers` are required by the RHI. RTX 3080 Ti (driver 617.42) supports them; the AMD iGPU and most Linux drivers don't. | T1.1 makes them optional. |
| B4 | Clip space/handedness | Negative viewport height + CW front face. Depth [0,1] same as D3D. Reverse-Z unchanged. |
| B5 | MSAA depth shared by the outline mask + resolve | Dynamic-rendering depth resolve. Fallback: a non-MSAA depth copy, as today. |
| B6 | DXGI waitable swapchain latency tuning (f793f9b) is lost | Present mode + `swapchain_maintenance1` present fences. Accept the difference until tuned. |
| B7 | Slang vs FXC semantics (`-fspv-reflect` doesn't emit semantics) | Explicit `vk::location`/`vk::binding` (S2), then native Slang (T3.12). Layout flags come from reflected locations (T3.5). |
| B9 | `External/imgui` is old: backends are only dx11, win32 and the legacy `imgui_impl_sdl`. There is no `imgui_impl_vulkan` or `imgui_impl_sdl2`, which T3.11 (M2) needs. `External/` is off-limits. | **Decided (owner, 2026-12-11): (a)**, as T1.9. (a): port the RHI-native `how-to-vulkan/src/renderer/imgui_renderer.*` (284+59 lines) into RHI-side code, adapted to imgui 1.89 (`ImTextureID` is `void*`, no `ImTextureID_Invalid`) and to push descriptors instead of bind groups. `External/` stays untouched. (b) Upgrade the vendored imgui (copied in-tree, not a submodule) to a version that has `imgui_impl_vulkan` with dynamic rendering. This touches `External/` and may break existing engine ImGui calls. |
| B8 | The editor's published-SRV handoff between threads (`m_published_output_srv` + generation) | Becomes an `ImTextureID` from `ImGui_ImplVulkan_AddTexture`, with descriptor-set lifetime managed by deferred release (T3.11). |
