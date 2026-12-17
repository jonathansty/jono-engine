require "dependencies"
require "vstudio"

premake.override(premake.vstudio.vc2010.elements, "configurationProperties", function(base, cfg)
    local calls = base(cfg)
    table.insert(calls, function(cfg)
        premake.vstudio.vc2010.element("PreferredToolArchitecture", nil, "x64")
    end)
    return calls
end)

-- Directories
RepoRoot = _MAIN_SCRIPT_DIR
BuildDir = "build"
ProjectsDir = BuildDir .. "/projects"
SourceDirectory = "Source/"
ExternalDirectory = "External/"

newoption {
    trigger = "with-tests",
    description = "Include the legacy CppUnitTest project (Source/tests)"
}

local function ConfigureFirstPartyWarnings()
    warnings "Extra"
    disablewarnings {
        "4100", -- Unreferenced formal parameter
        "4189", -- Local variable initialized but not referenced
        "4251", -- Needs dll-interface
        "4275", -- Non dll-interface class used as base
    }
    linkoptions { "/ignore:4099" }
end

-- First-party projects that need the engine feature macros (everything except CLI)
local function ConfigureFirstPartyProject()
    ConfigureFirstPartyWarnings()
    cppdialect "C++latest" -- D7: RHI headers need C++23
end

local function UseCLI()
    includedirs { SourceDirectory .. "cli" }
    links { "CLI" }
    LinkLibrary(LibFmt)
end

local function UseCore()
    UseCLI()
    includedirs { SourceDirectory .. "core" }
    links { "Core" }
    LinkLibrary(LibEnkiTS)
    LinkLibrary(LibTracy)
    LinkLibrary(LibHlslpp)
    LinkLibrary(LibRapidYaml)
end

local function UseGraphics()
    UseCore()
    includedirs { SourceDirectory .. "Graphics" }
    links { "Graphics" }
    LinkLibrary(LibRHI)
    LinkLibrary(LibSDL2)
    links(WindowsSystemLibs)
end

local function AddEngineIncludes()
    includedirs {
        SourceDirectory .. "cli",
        SourceDirectory .. "core",
        SourceDirectory .. "Graphics",
        SourceDirectory .. "Engine"
    }
    AddLibraryIncludes(LibFmt)
    AddLibraryIncludes(LibEnkiTS)
    AddLibraryIncludes(LibTracy)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibBox2D)
    AddLibraryIncludes(LibImgui)
    AddLibraryIncludes(LibSDL2)
    AddLibraryIncludes(LibRHI)
end

local function UseEngine()
    UseGraphics()
    includedirs { SourceDirectory .. "Engine" }
    links { "Engine" }
    LinkLibrary(LibBox2D)
    LinkLibrary(LibAssimp)
    LinkLibrary(LibImgui)
    LinkLibrary(LibImPlot)
end

local function UseEditor()
    UseEngine()
    includedirs { SourceDirectory .. "Editor" }
    links { "EditorLib" }
end

-- Executables that load the RHI need slang.dll and the DLLs it loads at runtime next to them
local function CopySlangRuntime()
    local OutDir = RepoRoot .. "/" .. BuildDir .. "/bin/%{prj.name}/%{cfg.buildcfg}"
    postbuildcommands {
        "copy /Y \"$(VULKAN_SDK)\\Bin\\slang*.dll\" \"" .. path.translate(OutDir, "\\") .. "\\\""
    }
end

workspace "jono-engine"
    location (BuildDir)
    configurations { "Debug", "Release" }
    platforms { "Win64" }
    cppdialect "C++latest"
    architecture "x86_64"
    systemversion "latest"
    language "C++"
    staticruntime "Off"
    -- TODO: Disable exception handling
    --   Blocked by fmt library and some command line parsing
    exceptionhandling "On"
    rtti "Off"
    objdir (BuildDir .. "/obj/%{prj.name}/%{cfg.buildcfg}")
    targetdir (BuildDir .. "/bin/%{prj.name}/%{cfg.buildcfg}")
    toolset "msc"
    startproject "Editor"

    includedirs { SourceDirectory }

    filter "toolset:msc*"
        justmycode "Off"
        buildoptions { "/permissive-", "/Zc:__cplusplus" }
        defines { "WIN64", "WIN32_LEAN_AND_MEAN", "NOMINMAX" }

    filter { "toolset:msc*", "action:vs*" }
        multiprocessorcompile "On"

    -- Workspace-wide so every project agrees on CRT / _ITERATOR_DEBUG_LEVEL
    filter "configurations:Debug"
        defines { "DEBUG" }
        symbols "FastLink"
        debugformat "c7"
        runtime "Debug"

    filter { "configurations:Debug", "action:ninja" }
        buildoptions { "/Z7" }
        linkoptions { "/DEBUG:FASTLINK" }

    filter "configurations:Release"
        defines { "NDEBUG" }
        optimize "On"
        runtime "Release"

    filter {}

group "Libraries"
    LibraryProject(LibEnkiTS)
    LibraryProject(LibTracy)
    LibraryProject(LibImgui)

    LibraryProject(LibImPlot)
        AddLibraryIncludes(LibImgui)
        filter {}

group "Engine"

project "CLI"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    ConfigureFirstPartyWarnings()

    files {
        SourceDirectory .. "cli/**.h",
        SourceDirectory .. "cli/**.cpp"
    }
    AddLibraryIncludes(LibFmt)
    filter {}

project "Core"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "core/**.h",
        SourceDirectory .. "core/**.hpp",
        SourceDirectory .. "core/**.inl",
        SourceDirectory .. "core/**.cpp"
    }
    if os.isfile(ExternalDirectory .. "hlslpp/include/hlsl++.natvis") then
        files { ExternalDirectory .. "hlslpp/include/hlsl++.natvis" }
    end

    includedirs { SourceDirectory .. "cli", SourceDirectory .. "core" }
    AddLibraryIncludes(LibFmt)
    AddLibraryIncludes(LibEnkiTS)
    AddLibraryIncludes(LibTracy)
    AddLibraryIncludes(LibRapidYaml)
    filter {}

project "Graphics"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "Graphics/**.h",
        SourceDirectory .. "Graphics/**.inl",
        SourceDirectory .. "Graphics/**.cpp"
    }

    includedirs { SourceDirectory .. "cli", SourceDirectory .. "core", SourceDirectory .. "Graphics" }
    AddLibraryIncludes(LibFmt)
    AddLibraryIncludes(LibEnkiTS)
    AddLibraryIncludes(LibTracy)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibRHI)
    AddLibraryIncludes(LibSDL2)
    filter {}

project "RHI"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    cppdialect "C++latest" -- RHI headers need C++23 (std::print, std::unreachable, ...)
    pchheader "rhi.pch.h"
    pchsource (SourceDirectory .. "RHI/rhi.pch.cpp")
    ConfigureFirstPartyWarnings()

    local VulkanSdk = os.getenv("VULKAN_SDK") or "C:/VulkanSDK"
    files {
        SourceDirectory .. "RHI/**.h",
        SourceDirectory .. "RHI/**.hpp",
        SourceDirectory .. "RHI/**.cpp"
    }
    defines { "GFX_API=GFX_API_VULKAN" }
    includedirs {
        SourceDirectory .. "RHI",
        VulkanSdk .. "/Include"
    }
    AddLibraryIncludes(LibSDL2)
    AddLibraryIncludes(LibImgui) -- imgui/imgui_renderer.cpp
    libdirs { VulkanSdk .. "/Lib" }
    links { "vulkan-1", "slang" }
    filter "files:Source/RHI/rhi_vma.cpp"
        enablepch "Off"
    filter {}

project "Engine"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    pchheader "engine.pch.h"
    pchsource (SourceDirectory .. "Engine/engine.pch.cpp")
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "Engine/**.h",
        SourceDirectory .. "Engine/**.inl",
        SourceDirectory .. "Engine/**.cpp",
        SourceDirectory .. "Engine/shaders/**.slang"
    }
    filter "files:**.slang"
        buildaction "None"
    filter {}

    includedirs {
        SourceDirectory .. "cli",
        SourceDirectory .. "core",
        SourceDirectory .. "Graphics",
        SourceDirectory .. "Engine"
    }
    AddLibraryIncludes(LibFmt)
    AddLibraryIncludes(LibEnkiTS)
    AddLibraryIncludes(LibTracy)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibRapidYaml)
    AddLibraryIncludes(LibBox2D)
    AddLibraryIncludes(LibAssimp)
    AddLibraryIncludes(LibImgui)
    AddLibraryIncludes(LibImPlot)
    AddLibraryIncludes(LibSDL2)
    AddLibraryIncludes(LibRHI)
    filter {}

project "EditorLib"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "Editor/**.h",
        SourceDirectory .. "Editor/**.inl",
        SourceDirectory .. "Editor/**.cpp"
    }

    includedirs {
        SourceDirectory .. "cli",
        SourceDirectory .. "core",
        SourceDirectory .. "Graphics",
        SourceDirectory .. "Engine",
        SourceDirectory .. "Editor"
    }
    AddLibraryIncludes(LibFmt)
    AddLibraryIncludes(LibEnkiTS)
    AddLibraryIncludes(LibTracy)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibBox2D)
    AddLibraryIncludes(LibImgui)
    AddLibraryIncludes(LibImPlot)
    AddLibraryIncludes(LibRHI)
    filter {}

group "Editor"

project "Editor"
    location (ProjectsDir)
    kind "ConsoleApp"
    language "C++"
    debugdir (RepoRoot)
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "EditorApp/**.h",
        SourceDirectory .. "EditorApp/**.cpp"
    }
    includedirs { SourceDirectory .. "EditorApp" }
    UseEditor()
    dependson { "SceneViewer", "PathFindingTest" }
    links { "SceneViewer", "PathFindingTest" }
    filter "toolset:msc*"
        linkoptions {
            "/WHOLEARCHIVE:SceneViewer.lib",
            "/WHOLEARCHIVE:PathFindingTest.lib"
        }
    filter {}
    CopyRuntimeFiles(LibSDL2)
    CopySlangRuntime()
    filter {}

group "Games"

local EditorDebugExe = RepoRoot .. "/" .. BuildDir .. "/bin/Editor/%{cfg.buildcfg}/Editor.exe"

project "SceneViewer"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    debugdir (RepoRoot)
    debugcommand (EditorDebugExe)
    debugargs { "--game", "/Types/Games/SceneViewer" }
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "SceneViewer/**.h",
        SourceDirectory .. "SceneViewer/**.cpp"
    }
    removefiles { SourceDirectory .. "SceneViewer/main.cpp" }
    includedirs { SourceDirectory .. "SceneViewer" }
    AddEngineIncludes()
    filter {}

project "PathFindingTest"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    debugdir (RepoRoot)
    debugcommand (EditorDebugExe)
    debugargs { "--game", "/Types/Games/PathFindingGame" }
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "PathfindingTest/**.h",
        SourceDirectory .. "PathfindingTest/**.cpp"
    }
    removefiles { SourceDirectory .. "PathfindingTest/main.cpp" }
    includedirs { SourceDirectory .. "PathfindingTest" }
    AddEngineIncludes()
    filter {}

group "Tools"

-- Smoke test for the Vulkan RHI: SDL window, swapchain, push descriptors. Run from the repo root.
project "RhiSmoke"
    location (ProjectsDir)
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++latest" -- RHI headers need C++23
    debugdir (RepoRoot)
    ConfigureFirstPartyWarnings()

    local SmokeVulkanSdk = os.getenv("VULKAN_SDK") or "C:/VulkanSDK"
    local SmokeOutDir = RepoRoot .. "/" .. BuildDir .. "/bin/%{prj.name}/%{cfg.buildcfg}"
    files {
        SourceDirectory .. "tools/RhiSmoke/**.cpp",
        SourceDirectory .. "tools/RhiSmoke/**.h",
        SourceDirectory .. "tools/RhiSmoke/**.slang"
    }
    defines { "GFX_API=GFX_API_VULKAN" }
    includedirs {
        SourceDirectory .. "RHI",
        SmokeVulkanSdk .. "/Include"
    }
    AddLibraryIncludes(LibSDL2)
    LinkLibrary(LibSDL2)
    LinkLibrary(LibImgui) -- the shared imgui static lib: core + legacy SDL2 backend (imgui_impl_sdl)
    libdirs { SmokeVulkanSdk .. "/Lib" }
    links { "RHI", "vulkan-1", "slang", "user32", "gdi32", "shell32", "advapi32", "ole32" }
    CopyRuntimeFiles(LibSDL2)
    postbuildcommands {
        -- slang.dll plus the DLLs it loads at runtime (slang-compiler, slang-glslang, slang-rt, ...)
        "copy /Y \"$(VULKAN_SDK)\\Bin\\slang*.dll\" \"" .. path.translate(SmokeOutDir, "\\") .. "\\\"",
        "{COPYFILE} \"" .. path.getabsolute(SourceDirectory .. "tools/RhiSmoke/smoke.slang") .. "\" \"" .. SmokeOutDir .. "\"",
        "{COPYFILE} \"" .. path.getabsolute(SourceDirectory .. "RHI/imgui/imgui.slang") .. "\" \"" .. SmokeOutDir .. "\""
    }
    filter {}

if _ACTION ~= "ninja" and _OPTIONS["with-tests"] then
group "Tests"

project "tests"
    location (ProjectsDir)
    kind "SharedLib"
    language "C++"
    debugdir (RepoRoot)
    ConfigureFirstPartyProject()

    files {
        SourceDirectory .. "tests/**.h",
        SourceDirectory .. "tests/**.cpp"
    }
    includedirs {
        SourceDirectory .. "tests",
        "$(VCInstallDir)UnitTest/include"
    }
    libdirs { "$(VCInstallDir)UnitTest/lib/x64" }
    UseEngine()
    CopyRuntimeFiles(LibSDL2)
    CopySlangRuntime()
    filter {}
end
