# Vulkan port — completed archive (S0–S2, S3 M1–M2)

Historical task tables, parallelisation map, and pre-M3 resume notes moved from [vulkan-port-plan.md](vulkan-port-plan.md) to keep active sessions lean.

## S0: Groundwork (D3D11 untouched)
Gate: D3D11 build boots. The `RHI` project compiles.

| ID | Task | Model | Files | Depends | Status |
|---|---|---|---|---|---|
| T0.1 | Copy `how-to-vulkan/src/gfx/**` + `core_log.h`, `core_assert.h`, `core_helpers.h`, `core/containers/array_proxy.h`, `core/hash.h` into `Source/RHI/`. Move the helpers into `Source/RHI/rhi_core/` (namespace `gfx::core`). Drop `texture_manager*`, `rhi_texture_manager*`, `stb_image.h`. | haiku | `Source/RHI/**` (new) | – | done (helpers in `gfx::core`, aliased back into `gfx`) |
| T0.2 | Remove SFML: `sf::WindowBase` → `struct NativeWindow { void* sdl_window; }`, surface via `SDL_Vulkan_CreateSurface`. `sf::FileInputStream` → `std::ifstream`. | sonnet | `Source/RHI/**` | T0.1 | done |
| T0.3 | premake `RHI` StaticLib (C++latest, `$(VULKAN_SDK)/Include`, links `vulkan-1`, `slang`). `rhi_vma.cpp` with `VMA_IMPLEMENTATION`. Not linked by the engine yet. | sonnet | `premake5.lua`, `dependencies.lua`, `Source/RHI/rhi_vma.cpp` | T0.1 | done (needs `slang.dll` next to exes later) |
| T0.4 | Split `vk_rhi.cpp` into `vk_rhi_device.cpp`, `vk_rhi_resources.cpp`, `vk_rhi_pipelines.cpp`, `vk_rhi_frame.cpp` (pure move). Lets S1 tasks run in parallel. | haiku | `Source/RHI/vulkan/*` | T0.2 | done (`vk_rhi_internal.h` holds `create_resource<T>`) |
| T0.5 | `Tools/ShaderCheck.cmd`: `slangc` over every engine shader entry point → SPIR-V, prints errors only. | haiku | `Tools/ShaderCheck.cmd` (new) | – | done (18 entries; slangc exits 0 on errors, so the script greps the log) |

## S1: RHI extensions + smoke app (D3D11 untouched; parallel tasks after T0.4)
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

## S2: Shaders compile with FXC and Slang (parallel with S0/S1)
Gate: D3D11 build boots and **renders identically** (owner eyeball: sponza, helmet). `ShaderCheck.cmd` passes.

| ID | Task | Model | Files | Depends | Status |
|---|---|---|---|---|---|
| T2.1 | Binding macros: `BIND_CB/SRV/UAV/SAMPLER(slot)` placed **before** declarations, emitting `[[vk::binding(slot+offset,0)]]` under `__SLANG__` (offsets per D5) and nothing otherwise. The existing `: register()` suffix macros expand to nothing under `__SLANG__`. Use two-level expansion so slot names expand before pasting (today `register(b##x)` with a named slot pastes `bBuffer_Global`). | sonnet | `shaders/Common.hlsl`, `shaders/CommonShared.h` | – | done (`*_SLOT` macros now include the `:` and live in `CommonShared.h`; FXC /Fc identical) |
| T2.2 | Apply the T2.1 macros to every resource declaration (mechanical). | haiku | `Source/Engine/shaders/**` | T2.1 | done |
| T2.3 | VS input: `SV_Position` → `POSITION`, `[[vk::location(N)]]` with N = `VertexLayoutFlags` bit index (Pos 0, Normal 1, Tangent0-3 2-5, UV0-3 6-9, Colour0-3 10-13). `g_ScreenPosition = vsOut.position.xy`. `Shader.cpp` semantic matching accepts `POSITION`. Also check `Common.hlsl:25` `#if VS_COMPILE`, which nothing appears to define (verify against Shader.cpp's define list). | sonnet | `Common.hlsl`, `Default2D.vx.hlsl`, `graphics/Shader.cpp` | T2.1 | done |
| T2.4 | `unsigned int` → `uint` in shared headers (C++ side: provide `uint` in `CommonShared.h` under `#ifdef __cplusplus`). Fix the float→uint warnings in `ForwardPlus.hlsl`. | haiku | `CommonShared.h`, `ForwardPlus.hlsl` | – | done |
| T2.3a | Shader-only Slang fixes found by T2.2: float4→float2 narrowing (`Common.hlsl:127`, `Default2D.px:9`), `Lighting.hlsl:168` mismatch, `Lighting.hlsl:173` duplicate `i`, `ForwardPlus_Cull` groupshared initializer. | sonnet (resumed T2.2 agent) | `Source/Engine/shaders/**` | T2.2 | done (also float4→float3 in Lighting/DebugPass, dp4→dp3 with w=0 verified; removed racy unconditional groupshared store) |
| T2.5 | `Buffer<uint>`/`RWBuffer<uint>` → `StructuredBuffer<uint>`/`RWStructuredBuffer<uint>`. On D3D, create those F+ buffers with structured (stride 4) SRV/UAV. | sonnet | `CommonScene.hlsl`, `ForwardPlus_Cull.hlsl`, `graphics/StructuredBuffer.cpp`, `Renderer.cpp` (F+ buffer creation only) | T2.1 | done |

## S3 M1–M2: The break (branch `vulkan-port`)
| ID | Task | Model | Files | Depends | Status |
|---|---|---|---|---|---|
| T3.0 | **Orchestrator design**: `GpuDevice`, `ImageStateTracker`, `FrameResources`, `DescriptorBindings`, `PipelineCache`, pass skeleton. | opus | headers only | S1, S2 | done |
| T3.1 | premake: engine links RHI, C++latest everywhere, remove DirectXTK/d3d11/d3dcompiler/dxgi/d2d libs + `FEATURE_D2D`. Delete `Source/Graphics/DX11`, `GraphicsResourceHandle`, `RenderInterface.h`. | haiku | `premake5.lua`, `dependencies.lua`, deletions | T3.0 | done |
| T3.2 | Upload queue + deferred release + CB ring implementation (thread-safe). | sonnet | `Source/Graphics/FrameResources.*` | T3.0 | done |
| T3.3 | `Texture`/`TextureHandle` on `gfx::ImageHandle` + upload queue. | haiku | `core/TextureResource.*` | T3.2 | done |
| T3.4 | `ConstantBuffer`, `GPUByteBuffer`/`GPUStructuredBuffer` on `gfx::BufferHandle`. | haiku | `graphics/ConstantBuffer.*`, `StructuredBuffer.*`, `GPUBuffer.h` | T3.2 | done |
| T3.5 | `Shader`/`ShaderCache`/`ShaderCompiler` → RHI `ShaderCache` (Slang), `VertexLayoutFlags` from reflected locations. | sonnet | `graphics/Shader.*`, `ShaderCache.*`, `ShaderCompiler.*` | T3.0 | done |
| T3.6 | `ModelResource` + `Material` (`PersistentUniformBuffer`, `MaterialInstance::update` byte size fix). | sonnet | `core/ModelResource.*`, `core/Material.*` | T3.3–T3.5 | done |
| T3.7 | `Graphics.cpp` presets → `gfx` state structs + samplers. | haiku | `graphics/Graphics.*` | T3.0 | done |
| T3.8 | `GraphicsThread` + `GameEngine` + `EngineWindow` → `GpuDevice`. | sonnet | `graphics/GraphicsThread.*`, `GameEngine.*`, `EngineWindow.*`, `EngineCfg.h` | T3.0 | done |
| T3.9 | `Renderer` compile pass: all targets created as `gfx` images, `m_light_buffers` per frame slot, `draw_post` M2 clear. | sonnet | `graphics/Renderer.*` | T3.0, T3.4 | done |
| T3.10 | Stub out `Debug`/`RendererDebug` DirectXTK draw, `Perf` GPU queries, 2D context D2D, `ShaderTypes.h` DirectXMath, `Editor/ThumbnailCache.cpp`. | haiku | listed files | T3.1 | done |
| T3.12 | Convert HLSL shaders to Slang (`*.slang`, explicit `[shader(...)]`, modules, `[[vk::binding(n, 0)]]`, `Tools/ShaderCheck.cmd`). | sonnet | `Source/Engine/shaders/**`, `Tools/ShaderCheck.cmd`, `CONVENTIONS.md` | T3.0 | done |
| T3.13 | RHI: `IRHIPipeline::get_push_descriptor_binding_mask()`, `gfx::BlendPreset::Alpha` ONE/ZERO alpha parity. | haiku | `rhi.h`, `vk_rhi_pipelines.cpp`, `vk_rhi_types.h` | T3.0 | done |
| T3.11 | ImGui via `gfx::ImGuiRenderer` + `unregister_texture` + editor viewport texture. | sonnet | `GraphicsThread.cpp`, `Editor/EditorHost.cpp`, `Source/RHI/imgui/imgui_renderer.*` | M1 | done |

## Parallelisation map (S0–S3)
```
S0: T0.1 → {T0.2, T0.3} → T0.4                       T0.5 ∥
S2: T2.1 → {T2.2, T2.3, T2.5} ;  T2.4 ∥               (all ∥ S0)
S1: after T0.4: {T1.1, T1.2, T1.3, T1.4, T1.6, T1.7} ∥ ; T1.5 after T1.3 ; T1.8 last
S3: T3.0 → {T3.1, T3.2, T3.5, T3.7, T3.8} ∥ → {T3.3, T3.4, T3.10} → {T3.6, T3.9} → M1 gate → T3.11 → M2 …
    T3.12 (Slang conversion) ∥ from T3.0 onward; must land before M3
```
