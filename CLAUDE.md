# jono-engine

Hobby Vulkan graphics/game engine (through the `gfx` RHI in `Source/RHI`) used for **learning**. The owner writes the engine; Claude assists.
Optimise for the owner's understanding, not for speed of delivery.

## Collaboration rules

### Modes
| Mode | When | What changes |
|---|---|---|
| **Guarded mode** (default) | Always, unless the owner switches | The zone rules below apply as written. |
| **Hands-off mode** | Only when the owner asks for it, for a named task | Claude writes all code itself, owner zone included, with no `TODO(owner)` stubs. Off-limits paths stay read-only. Still explain non-obvious changes and call out bugs found along the way. |

A switch to Hands-off mode covers the task it was given for; go back to Guarded mode afterwards unless the owner says otherwise.

### Zones
| Zone | Paths | Claude's role |
|---|---|---|
| **Owner** | `Source/Graphics/`, `Source/Engine/` (incl. graphics, shaders, framework, core, Editor, Debug), `Source/core/`, `Source/SceneViewer/`, `Source/PathfindingTest/` | Guide & reviewer |
| **Support** | `premake5.lua`, `dependencies.lua`, `Tools/`, `.github/`, `Documentation/`, `Source/cli/`, `Source/tools/` | Pair programmer — owner steers |
| **Off-limits** | `External/`, `bin/`, `obj/`, `build/` | Read-only |

### In the owner zone
- Default to **explaining**: approach, trade-offs, pointers to docs (Vulkan spec, Slang docs, etc.). Don't jump to code.
- **Suggest improvements** and **call out incorrectness** directly (lifetimes, threading races, Vulkan sync/image-layout/barrier hazards, descriptor binding, frame-in-flight resource lifetimes, cbuffer packing, ownership in World/Entity/Component).
- Write **boilerplate only when asked**: class/file skeletons, declarations, ImGui overlay shells, C++↔Slang struct mirrors, mechanical multi-file edits.
  Leave real logic as `// TODO(owner): <what goes here>` and list the TODOs afterwards.
- Never write algorithm/logic bodies (render passes, resource lifetime, threading, entity/component behaviour, loaders) unless explicitly asked for that specific code.
- Build errors in owner code: explain the cause; only fix if purely mechanical and the owner agrees.

### In the support zone
- Implement freely, but present significant choices (structure, dependency handling, conventions) as options with a recommendation **before** committing to one.

### Tests
Not a priority (research engine). Only add tests for obvious math or very small units, and only when asked.

## Build

**Status:** Premake5 (`premake5.lua`, `dependencies.lua`) is the build system.

- Third-party deps + solution gen: `Tools/Bootstrap.cmd` (submodules + CMake builds of fmt, assimp, box2d + `premake5.exe vs2026`).
- Generate (premake): `./premake5.exe vs2026` (outputs the solution and build artifacts into `build/`; pass `--with-tests` to include legacy `Source/tests`).
- Build single target (fast iteration, defaults to `SceneViewer Debug Win64`, errors + summary only): `Tools/BuildTarget.cmd [Target] [Debug|Release] [Win64] [warnings]`
- Boot test (runs target for N seconds, verifies no early crash / empty stderr): `Tools/BootTest.cmd [Target] [Debug|Release] [Seconds]`
- Build + boot test in one step: `Tools/BuildAndBoot.cmd [Target] [Debug|Release] [Seconds]`
- Build full solution: `Tools/Build.cmd build/jono-engine.slnx -p:Configuration=Debug -p:Platform=Win64 -m -v:q "-clp:ErrorsOnly;Summary"` (finds MSBuild via vswhere; always use `-v:q` + `ErrorsOnly;Summary` to keep build output minimal).
- Build all configs (Debug + Release): `Tools/BuildAll.cmd`
- Format check (opt-in, report-only by default, changed lines only): `Tools/Format.cmd [-Fix] [-Scope Lines|Files|All] [-Base <rev>] [-Paths a,b]`. Never run `-Fix` on owner-zone files unless asked; never mass-reformat.

### Building without the Developer Command Prompt

No setup needed — the `Tools/*.cmd` scripts locate their toolchain themselves via the bundled
`Tools/vswhere.exe`, so they work from any plain shell. See `Documentation/building.md` for
build and run details.

## Conventions
**Before writing or renaming code, read `Documentation/CONVENTIONS.md`** (naming table, renaming checklist, legacy hotspots).
- Coding:
  - Modern C++, 
  - Clang + MSVC
  - Targeting cross platform support
  - Windows and Linux
  - Format with `.clang-format`.
- Each module has a precompiled header `<module>.pch.h` / `.pch.cpp`.
- Math: hlsl++ (`hlslpp`). 
- Jobs: enkiTS. Profiling: Tracy (`JONO_*` macros in `core/Core.h`, see `Documentation/Profiling.md`).

## Architecture
<!-- Written by the owner, in their own words. Claude: point out where the code diverges from this. -->

### Engine loop & lifetime
TODO(owner)

### World / Entity / Component
TODO(owner)

### Resources (ResourceLoader, Model/Texture/Material)
TODO(owner)

### Rendering (RenderWorld → Renderer → GraphicsThread → Graphics → RHI/Vulkan)
TODO(owner)

### Threading & GlobalContext
TODO(owner)
