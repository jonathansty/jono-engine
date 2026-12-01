# Coding conventions (agent reference)

Derived from the codebase and owner guidelines. **New/edited code follows this file** — don't copy inconsistent surrounding code.

## Naming
| Kind | Style | Example |
|---|---|---|
| Type / class / struct / enum | PascalCase | `RenderWorld`, `EntityHandle` |
| Interface | `I` + PascalCase | `IRenderInterface` |
| Method / free function (public & private) | `snake_case`, verb first | `create_entity()`, `get_root()` |
| Accessors | `get_x` / `set_x` / `is_x` / `has_x` (bool getters use `is_`/`has_`) | `get_position()`, `is_visible()` |
| Member (any access) | `m_` + `snake_case` | `m_render_interface`, `m_is_open` |
| Plain-data / POD / cbuffer struct field | `snake_case`, no prefix | `view_position`, `num_lights` |
| Static member / file static / function-local static | `s_` + `snake_case` | `s_max_keys` |
| Global | `g_` + `snake_case` | `g_window_data` |
| Constant (`constexpr` / `static const`, any scope incl. locals) | `c_` + `snake_case` | `c_max_lights`, `c_invalid_id` |
| Local / parameter | `snake_case`, no prefix | `game_cfg`, `buffer_desc` |
| Enum | Prefer `enum class` + PascalCase values; `struct X { enum Enum ... }` wrapper allowed (see Enums) | `ResourceStatus::Loading` |
| Namespace | PascalCase | `Graphics`, `Helpers` |
| Macro | UPPER_SNAKE | `ENGINE_API`, `ASSERT` |
| File | PascalCase = main type | `EngineWindow.h/.cpp` |
| PCH | `<module>.pch.h/.cpp` (all lowercase) | `engine.pch.h`, `sceneviewer.pch.h` |
| Tests | `<Area>.tests.cpp`, Area = type/module name in PascalCase | `World.tests.cpp`, `SceneManager.tests.cpp` |
| HLSL | see HLSL section | `DefaultGGX.px.hlsl` |

No Hungarian notation: no type/kind prefixes or suffixes (`m_p_device`, `m_b_ghost`, `p_wfx`, `body_ptr`, `world_ref`). Bools read as predicates instead (`m_is_ghost`).

Exceptions: keep external APIs' names as-is (std, ImGui, D3D11/DXGI, Box2D, XAudio2, Media Foundation, DirectWrite/Direct2D, enkiTS, SDL). Overrides of third-party virtuals keep the third-party name (`b2ContactListener::BeginContact`, `b2Draw::DrawPolygon`, `IXAudio2VoiceCallback::On*`, `enkiTS::ITaskSet::ExecuteRange`, CppUnitTest `ToString`). Reflection field names (`builder.field("WindowTitle", ...)`) are serialized data — **never rename them**.

## HLSL
- Entry-point files: `PascalName.<stage>.hlsl` with stage `vx` (vertex), `px` (pixel), `cs` (compute). Include-only files: `PascalName.hlsl`.
- Shader globals (cbuffer members, textures, samplers, structured buffers): `g_PascalCase` (`g_View`, `g_Lights`, `g_SamplerLinearClamp`).
- Struct fields in headers shared with C++ (`shaders/CommonShared.h`): follow the C++ POD rule (`snake_case`); padding `pad0`, `pad1`, ...
- Exception: cbuffers that mirror a C++ struct field-for-field (material data, e.g. `GlobalMaterialData` ↔ `Material.h`) keep the C++ `snake_case` field names.
- Slot macros shared with C++: UPPER_SNAKE (`BUFFER_GLOBAL`, `TEXTURE_CSM`, `SAMPLER_LINEAR`).
- Runtime shader paths are case-sensitive on Linux: `Source/Engine/shaders/...`.
- Macros: UPPER_SNAKE (include guards: `COMMON_SHARED_H`, never leading underscore + capital). Exception: the C++/HLSL type-alias shims in `CommonShared.h` (`float4`, `f32`, `vec3`, ...) mirror type names.

## Enums
Prefer `enum class` with an explicit underlying type when the value crosses an integer boundary (cbuffer, ImGui combo, array index, serialization):
- To integer: add `ENUM_UNDERLYING_TYPE(E)` (`core/Types.h`) after the enum, then `*value` yields the underlying integer.
- From integer: `static_cast<E>(i)`.
- Bit flags: `ENUM_BITFLAGS(E)` adds `&`, `|`, `|=`, `<<`, `>>` and `any()` (operating on the enum's underlying type), plus `*value`.

The `struct X { enum Enum { ... }; }` wrapper is allowed but not preferred. Use it only when implicit integer conversion is used so often that the casts hurt readability (e.g. `SceneViewer.cpp` `DebugVisualizeMode`).

## Style (described by `.clang-format`, not enforced)
Layout is written by hand for readability; `.clang-format` describes the house style but nothing runs it automatically.
- `Tools/Format.cmd` reports on lines you changed (`-Fix` to apply, `-Scope Files|All` to widen). Use `// clang-format off/on` around deliberate hand layout (tables, aligned data).
- Never mass-reformat files you didn't otherwise change; keep any formatting-only change in its own commit.
- `.editorconfig` handles indentation, final newline and trailing whitespace; `.gitattributes` handles line endings. `.clang-format-ignore` lists third-party code and HLSL.
- 4 spaces (`UseTab: Never` in `.clang-format`), Allman braces, `#pragma once`, no column limit.
- Wrapped arguments and ternaries indent by one level (4) rather than aligning to the open bracket; `?`/`:` start the continuation line.
- East const: `T const&`, `T const*`. Pointer binds left: `T* p`.
- Numeric aliases: `s32`, `u32`, `u64`, `f32`, `f64`; explicitly qualify standard library types (`std::string`, `std::shared_ptr`, `std::unique_ptr`, `std::vector`).
- Include order in `.cpp`: module pch first (matching exact on-disk casing, e.g. `"sceneviewer.pch.h"`), then own header.
- `override` on every override (without redundant `virtual`); `final` on leaf classes; `= delete` copy for owning types.
- Reflection macros: `CLASS_BASE(T)` for the first reflected class in a hierarchy (declares `virtual get_type()`), `CLASS(T, Base)` only when `Base` is itself reflected (adds `Super`, marks `get_type()` `override`).
- Init members in-class (`T* m_ptr = nullptr;`).

## Portability (Clang + Linux targets)
- `#include` paths must match on-disk case (`core/` ≠ `Core/`, `singleton.h` ≠ `Singleton.h`).
- Use standard `alignas(16)` instead of MSVC-only `__declspec(align(16))`.
- No MSVC-only extensions in new code (`__super`, `sprintf_s`, `sscanf_s`).

## Renaming checklist (legacy → convention)
1. Grep the old name across `Source/` first; generic names (`update`, `get`, `clear`) collide with std/rttr — scope by receiver type, not global replace.
2. Renaming a virtual: every override must carry `override`, or it silently stops overriding.
3. Leave rttr property strings unchanged; update the `&Class::Method` pointers.
4. Line endings come from `.gitattributes` (LF in the repo, native on checkout); don't mix endings within a file.
5. Build (`Tools/Build.cmd …`) and confirm zero `error C####` before/after.

## Remaining inconsistent hotspots
First-party methods and members are now `snake_case` / `m_snake_case` throughout (only third-party overrides keep PascalCase). What is left:
- Hungarian names: `GameEngine.*` (`ContactData::act_this_ptr`, `fix_a_ptr`, `contact_listener_ptr`, `p_dxgi_debug`), `graphics/2DRenderContext.*` (`image_ptr`, `geometry_ptr`, `geometry_sink_ptr`, `text_ref`), locals in `Sound.cpp` / `AudioDecoder.cpp`.
- File ≠ main type: `GameSettings.h` (`GameCfg`), `graphics/2DRenderContext.h` (`D2DRenderContext`), `core/singleton.h` (`TSingleton`), `Visibility.h` (`VisibilityManager`), `RendererDebug.h` (`RendererDebugTool`), `AudioSystem.h` (`XAudioSystem`), `SceneViewer/Overlays.h` (`EntityDebugOverlay`).
- `SceneViewer/Components.h` declares global `ModelComponent` / `LightComponent` / `CameraComponent`, shadowing the names of `Framework::` components in `framework/CoreComponents.h`.
- `core/Types.h` has `using std::string` etc., contradicting "explicitly qualify standard library types".
- Plain `enum Timer` in `Debug/MetricsOverlay.h` (used as an array index; see Enums).
- Accessor naming judgement calls: `Math::center()`, `MetricsOverlay` `average()`/`last()`, `GameEngine::want_capture_mouse/keyboard()`, `RenderWorldLight::get_casts_shadow()`.
- HLSL: `static const float PI` (`Lighting.hlsl`) and `groupshared lds*` (`ForwardPlusCull.cs.hlsl`) aren't covered by the HLSL rules yet.

## Known broken / unbuilt code (not naming)
- `FEATURE_XAUDIO` is never defined; with it on, `Sound.cpp` fails to compile (`~VoiceCallback() override` on a base without a virtual destructor; `get_xaudio` not on `IAudioSystem`).
- `shaders/Whitebox.px.hlsl` / `WhiteboxOpaque.px.hlsl` are unused and fail to compile (`input.uv` doesn't exist).
- `Source/EngineTests/` isn't part of any build.
- Linux: `Identifier::create_guid` and `IPlatformIO` only have Win64 implementations; `create_guid` uses `static_assert(false)` in the non-Windows branch.
