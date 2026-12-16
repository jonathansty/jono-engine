# Building

How to build and run the engine. The build system is Premake5
(`premake5.lua`, `dependencies.lua`); the generated solution and all build
artifacts live under `build/` (generated output — never edit it by hand).

## Requirements

* Windows 10 or newer
* Visual Studio 2022 or newer, with the C++ toolset
* CMake — only needed by `Tools\Bootstrap.cmd` for the third-party builds
* [Vulkan SDK](https://vulkan.lunarg.com/sdk/home) 1.4 or newer (developed against 1.4.363.1).
  The installer sets the `VULKAN_SDK` environment variable, which the build uses for:
  * headers and `vulkan-1.lib` (`LibRHI` in `dependencies.lua`),
  * Slang (`slang.lib`, and the `slang*.dll` files copied next to each executable after the build),
  * `slangc.exe` for `Tools\ShaderCheck.cmd`.
  If `VULKAN_SDK` is not set, the build falls back to `C:/VulkanSDK`. Debug builds turn on the
  validation layers, which also come with the SDK.

No Visual Studio *Developer Command Prompt* setup is required; see
[Building without the Developer Command Prompt](#building-without-the-developer-command-prompt).

## First-time setup

After cloning the repo:

1. Run `Tools\Bootstrap.cmd` — initialises the submodules, builds
   fmt/assimp/box2d with CMake, and generates the solution
   (`build\jono-engine.slnx`) with Premake.
2. Build the solution with `Tools\Build.cmd`, or open
   `build\jono-engine.slnx` in Visual Studio.

After changing `premake5.lua` or `dependencies.lua`, regenerate with
`premake5.exe vs2026`. For fast single-project iteration,
`Tools\BuildTarget.cmd [Target] [Debug|Release]` builds one project.

## Building without the Developer Command Prompt

No VS Developer Command Prompt setup is required. Every `Tools/*.cmd` script
locates its toolchain with the bundled `Tools/vswhere.exe` (e.g.
`Tools\vswhere.exe -latest -requires Microsoft.Component.MSBuild
-find MSBuild\**\Bin\MSBuild.exe`). So from a plain cmd/PowerShell session
just run the `Tools/*.cmd` scripts directly — never invoke `msbuild`/`devenv`
by hand expecting it to be on PATH. If a build fails with "msbuild is not
recognized", the fix is to route through `Tools\Build.cmd`, not to hunt for
the PATH.

## Running

The build output goes to `build\bin\<Project>\<Config>\` (e.g.
`build\bin\Editor\Debug\Editor.exe`).

The solution contains multiple projects, but only **Editor** is an
executable. **SceneViewer** and **PathFindingTest** are game modules that the
Editor host loads at startup — they are not standalone binaries.

**Always use the root of the repository as the working directory** when
running the application: asset and scene paths are resolved relative to it.
The Visual Studio projects are pre-configured for this (`debugdir` is set to
the repo root in `premake5.lua`), so pressing F5 on any project just works.

From a command line (run from the repo root):

```
build\bin\Editor\Debug\Editor.exe                          # editor host, default scene (res:/Scenes/default.scene)
build\bin\Editor\Debug\Editor.exe --game SceneViewer       # run the SceneViewer game
build\bin\Editor\Debug\Editor.exe --game PathFindingGame   # run the PathFindingTest game
```

`--game` accepts a bare name (the `/Types/Games/` prefix is added
automatically) or a full type path (`/Types/Games/SceneViewer`). `--scene`
overrides the scene that gets loaded.

When you debug the SceneViewer or PathFindingTest projects in Visual Studio,
Visual Studio launches `Editor.exe` with `--game /Types/Games/<game>` and the
repo root as working directory, exactly as configured by
`debugcommand`/`debugargs`/`debugdir` in `premake5.lua`.
