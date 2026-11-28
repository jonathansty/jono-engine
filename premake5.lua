require "dependencies"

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
    LinkLibrary(LibOptick)
    LinkLibrary(LibHlslpp)
    LinkLibrary(LibRapidYaml)
    LinkLibrary(LibBox2D)
end

local function UseGraphics()
    UseCore()
    includedirs { SourceDirectory .. "Graphics" }
    links { "Graphics" }
    LinkLibrary(LibDirectXTK)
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
    AddLibraryIncludes(LibOptick)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibRapidYaml)
    AddLibraryIncludes(LibBox2D)
    AddLibraryIncludes(LibAssimp)
    AddLibraryIncludes(LibImgui)
    AddLibraryIncludes(LibImPlot)
    AddLibraryIncludes(LibSDL2)
    AddLibraryIncludes(LibDirectXTK)
end

local function UseEngine()
    UseGraphics()
    includedirs { SourceDirectory .. "Engine" }
    links { "Engine" }
    LinkLibrary(LibAssimp)
    LinkLibrary(LibImgui)
    LinkLibrary(LibImPlot)
end

local function UseEditor()
    UseEngine()
    includedirs { SourceDirectory .. "Editor" }
    links { "EditorLib" }
end

workspace "jono-engine"
    location (BuildDir)
    configurations { "Debug", "Release" }
    platforms { "Win64" }
    cppdialect "C++20"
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
        multiprocessorcompile "On"
        buildoptions { "/permissive-", "/Zc:__cplusplus", "/FS" }
        defines { "WIN64", "WIN32_LEAN_AND_MEAN", "NOMINMAX" }

    -- Workspace-wide so every project agrees on CRT / _ITERATOR_DEBUG_LEVEL
    filter "configurations:Debug"
        defines { "DEBUG" }
        symbols "On"
        runtime "Debug"

    filter "configurations:Release"
        defines { "NDEBUG" }
        optimize "On"
        runtime "Release"

    filter {}

group "Libraries"
    LibraryProject(LibEnkiTS)
    LibraryProject(LibOptick)
    LibraryProject(LibImgui)

    LibraryProject(LibImPlot)
        AddLibraryIncludes(LibImgui)
        filter {}

group "Engine"

project "CLI"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    pchheader "cli.pch.h"
    pchsource (SourceDirectory .. "cli/cli.pch.cpp")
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
    pchheader "core.pch.h"
    pchsource (SourceDirectory .. "core/core.pch.cpp")
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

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
    AddLibraryIncludes(LibOptick)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibRapidYaml)
    AddLibraryIncludes(LibBox2D)
    dependson { "CLI" }
    filter {}

project "Graphics"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    pchheader "Graphics.pch.h"
    pchsource (SourceDirectory .. "Graphics/Graphics.pch.cpp")
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

    files {
        SourceDirectory .. "Graphics/**.h",
        SourceDirectory .. "Graphics/**.inl",
        SourceDirectory .. "Graphics/**.cpp"
    }

    includedirs { SourceDirectory .. "cli", SourceDirectory .. "core", SourceDirectory .. "Graphics" }
    AddLibraryIncludes(LibFmt)
    AddLibraryIncludes(LibEnkiTS)
    AddLibraryIncludes(LibOptick)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibRapidYaml)
    AddLibraryIncludes(LibBox2D)
    AddLibraryIncludes(LibDirectXTK)
    AddLibraryIncludes(LibSDL2)
    dependson { "Core" }
    links { "Core" }
    filter {}

project "Engine"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    pchheader "engine.pch.h"
    pchsource (SourceDirectory .. "Engine/engine.pch.cpp")
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

    files {
        SourceDirectory .. "Engine/**.h",
        SourceDirectory .. "Engine/**.inl",
        SourceDirectory .. "Engine/**.cpp",
        SourceDirectory .. "Engine/shaders/**.hlsl"
    }
    filter "files:**.hlsl"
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
    AddLibraryIncludes(LibOptick)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibRapidYaml)
    AddLibraryIncludes(LibBox2D)
    AddLibraryIncludes(LibAssimp)
    AddLibraryIncludes(LibImgui)
    AddLibraryIncludes(LibImPlot)
    AddLibraryIncludes(LibSDL2)
    AddLibraryIncludes(LibDirectXTK)
    dependson { "Core", "Graphics" }
    links { "Core", "Graphics" }
    filter {}

project "EditorLib"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    pchheader "editor.pch.h"
    pchsource (SourceDirectory .. "Editor/editor.pch.cpp")
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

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
    AddLibraryIncludes(LibOptick)
    AddLibraryIncludes(LibHlslpp)
    AddLibraryIncludes(LibRapidYaml)
    AddLibraryIncludes(LibBox2D)
    AddLibraryIncludes(LibAssimp)
    AddLibraryIncludes(LibImgui)
    AddLibraryIncludes(LibImPlot)
    AddLibraryIncludes(LibSDL2)
    AddLibraryIncludes(LibDirectXTK)
    dependson { "Engine" }
    links { "Engine" }
    filter {}

group "Editor"

project "Editor"
    location (ProjectsDir)
    kind "ConsoleApp"
    language "C++"
    debugdir (RepoRoot)
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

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
    pchheader "sceneviewer.pch.h"
    pchsource (SourceDirectory .. "SceneViewer/SceneViewer.pch.cpp")
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

    files {
        SourceDirectory .. "SceneViewer/**.h",
        SourceDirectory .. "SceneViewer/**.cpp"
    }
    removefiles { SourceDirectory .. "SceneViewer/main.cpp" }
    includedirs { SourceDirectory .. "SceneViewer" }
    AddEngineIncludes()
    dependson { "Engine" }
    filter {}

project "PathFindingTest"
    location (ProjectsDir)
    kind "StaticLib"
    language "C++"
    debugdir (RepoRoot)
    debugcommand (EditorDebugExe)
    debugargs { "--game", "/Types/Games/PathFindingGame" }
    pchheader "PathFindingTest.pch.h"
    pchsource (SourceDirectory .. "PathfindingTest/PathFindingTest.pch.cpp")
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

    files {
        SourceDirectory .. "PathfindingTest/**.h",
        SourceDirectory .. "PathfindingTest/**.cpp"
    }
    removefiles { SourceDirectory .. "PathfindingTest/main.cpp" }
    includedirs { SourceDirectory .. "PathfindingTest" }
    AddEngineIncludes()
    dependson { "Engine" }
    filter {}

group "Tests"

project "tests"
    location (ProjectsDir)
    kind "SharedLib"
    language "C++"
    debugdir (RepoRoot)
    pchheader "tests.pch.h"
    pchsource (SourceDirectory .. "tests/tests.pch.cpp")
    ConfigureFirstPartyWarnings()

    defines { "FEATURE_D2D" }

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
    filter {}
