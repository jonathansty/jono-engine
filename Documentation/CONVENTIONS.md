# Coding conventions (agent reference)

Derived from the codebase and owner guidelines. **New/edited code follows this file** — don't copy inconsistent surrounding code.

## Naming
| Kind | Style | Example |
|---|---|---|
| Type / class / struct / enum | PascalCase | `RenderWorld`, `EntityHandle` |
| Interface | `I` + PascalCase | `IRenderInterface` |
| Method / free function (public & private) | `snake_case`, verb first | `create_entity()`, `get_root()` |
| Accessors | `get_x` / `set_x` / `is_x` / `has_x` | `get_visible()`, `is_valid()` |
| Member (any access) | `m_` + `snake_case` | `m_render_interface`, `m_is_open` |
| Plain-data / POD / cbuffer struct field | `snake_case`, no prefix | `view_position`, `num_lights` |
| Static member / file static | `s_` + `snake_case` | `s_max_keys` |
| Global | `g_` + `snake_case` | `g_window_data` |
| Constant (`constexpr`/`static const`) | `c_` + `snake_case` | `c_max_lights`, `c_invalid_id` |
| Local / parameter | `snake_case`, no prefix | `game_cfg`, `buffer_desc` |
| Enum | `enum class` + PascalCase values (no `struct { enum ... }` wrappers) | `ResourceStatus::Loading` |
| Namespace | PascalCase | `Graphics`, `Helpers` |
| Macro | UPPER_SNAKE | `ENGINE_API`, `ASSERT` |
| File | PascalCase = main type | `EngineWindow.h/.cpp` |
| PCH | `<module>.pch.h/.cpp` (lowercase) | `engine.pch.h` |
| Tests | `<area>.tests.cpp` | `world.tests.cpp` |
| HLSL | `Name.px.hlsl` / `Name.vx.hlsl`; cbuffer fields `g_Pascal` | `DefaultGGX.px.hlsl` |

Exceptions: keep external APIs' names (ImGui, D3D11, rttr, std) as-is; rttr property strings (`.property("name", ...)`) are serialized data — **never rename them**.

## Style (enforced by `.clang-format`)
- 4 spaces (`UseTab: Never` in `.clang-format`), Allman braces, `#pragma once`, no column limit.
- East const: `T const&`, `T const*`. Pointer binds left: `T* p`.
- Numeric aliases: `s32`, `u32`, `u64`, `f32`, `f64`; explicitly qualify standard library types (`std::string`, `std::shared_ptr`, `std::unique_ptr`, `std::vector`).
- Include order in `.cpp`: module pch first (matching exact on-disk casing, e.g. `"SceneViewer.pch.h"`), then own header.
- `override` on every override (without redundant `virtual`); `final` on leaf classes; rely on `CLASS(Derived, Base)` for `Super`; `= delete` copy for owning types.
- Init members in-class (`T* m_ptr = nullptr;`).

## Portability (Clang + Linux targets)
- `#include` paths must match on-disk case (`core/` ≠ `Core/`, `singleton.h` ≠ `Singleton.h`).
- Use standard `alignas(16)` instead of MSVC-only `__declspec(align(16))`.
- No MSVC-only extensions in new code (`__super`, `sprintf_s`, `sscanf_s`).

## Renaming checklist (legacy → convention)
1. Grep the old name across `Source/` first; generic names (`update`, `get`, `clear`) collide with std/rttr — scope by receiver type, not global replace.
2. Renaming a virtual: every override must carry `override`, or it silently stops overriding.
3. Leave rttr property strings unchanged; update the `&Class::Method` pointers.
4. Working copy is CRLF (`core.autocrlf=true`); don't introduce LF lines.
5. Build (`Tools/Build.cmd …`) and confirm zero `error C####` before/after.

## Remaining inconsistent hotspots (`PascalCase` methods / `m_PascalCase` / `_snake_case` members)
- Mixed `PascalCase` methods & `m_PascalCase` members: `EngineWindow.*`, `Graphics/GraphicsDevice.h`, `framework/` (`World`, `Entity`, `Component`), `EngineLoop.*`, `SceneViewer.*`.
- Mixed `_snake_case` members & `PascalCase` public methods: `graphics/Renderer.*`, `graphics/RenderWorld.*`, `graphics/2DRenderContext.*`, `core/Material.h`, `SceneViewer/Components.*`.
