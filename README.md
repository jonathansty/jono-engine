# Jono Engine [![build-action](https://github.com/jonathansty/jono-engine/actions/workflows/main.yml/badge.svg)](https://github.com/jonathansty/jono-engine/actions/workflows/main.yml)

![Screenshot of the engine running as application](https://github.com/jonathansty/jono-engine/blob/main/Documentation/Images/readme_engine.png?raw=true)

Hobby engine mainly used for experimentation and learning purposes. This code is not intended to be used as production ready code but mostly as a playground and test area for learning about graphics, game engines and video game programming in general.

Originally this engine was a 2D only engine developed by Kevin Hoefman as part of the programming course of [Digital Arts and Entertainment](https://www.digitalartsandentertainment.be/). After my studies I took this engine and made some significant changes to it to migrate this to use D3D11 but still support the 2D portion of the drawing for quick prototyping of algorithms (For example pathfinding).

Some notable changes to the engine are:
* D2D backend migrated to D3D11, then to Vulkan through a small RHI (`Source/RHI`, from [how-to-vulkan](https://github.com/jonathansty/how-to-vulkan)) with Slang shaders
* Added ImGui debug tooling and framework to the engine to allow games to populate and create new debug windows
* Graphics:
	* Forward rendering pass with PBR lighting
	* Cascade Shadow mapping
	* Simple gpu query based profiling for main rendering passes
* Integrated Tracy for CPU profiling (GPU zones are not wired up for Vulkan yet). See `Documentation/Profiling.md`.
* Added thread-safe logging framework:
	* Output log window in imgui supports colouring, filtering and 'auto scroll'.
* ... 

# Overview
The engine depends on the following libraries:
* [hlslpp](https://github.com/redorav/hlslpp): Flexible math library that mimicks hlsl behaviours for various types.
* [assimp](https://github.com/assimp/assimp): model loading middleware to support different formats 
* [imgui](https://github.com/ocornut/imgui): immediate mode debugging and UI
* [Tracy](https://github.com/wolfpld/tracy): Performance Profiling
* [Vulkan SDK](https://vulkan.lunarg.com/sdk/home): Vulkan loader, validation layers and the [Slang](https://shader-slang.org/) shader compiler
* [Premake5](https://premake.github.io/): to generate the projects
# Building
## Requirements
* Windows 10
* [CMake](https://cmake.org/download/)
* [Vulkan SDK](https://vulkan.lunarg.com/sdk/home) 1.4 or newer (the installer sets `VULKAN_SDK`)
* [VS2022](https://visualstudio.microsoft.com/downloads/)

> **Note:** the engine and its build setup currently target Windows only (MSVC + Vulkan). Cross-platform support was in place at one point but is no longer tested or maintained.

## Compiling
After cloning the repo the following steps must be executed in order:
1. Run `Tools\Bootstrap.cmd` (initialises submodules, builds fmt/assimp/box2d with CMake and generates the solution with Premake).
2. Open `build\jono-engine.slnx`.
