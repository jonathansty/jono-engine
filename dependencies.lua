DependenciesRoot = "External/"

LibAssimp = {
    Name = "assimp",
    Path = DependenciesRoot .. "assimp/",
    Includes = {
        DependenciesRoot .. "assimp/include",
        "build/assimp/x64/include"
    },
    DebugLibDirs = {
        "build/assimp/x64/lib/Debug",
        "build/assimp/x64/contrib/zlib/Debug"
    },
    ReleaseLibDirs = {
        "build/assimp/x64/lib/Release",
        "build/assimp/x64/contrib/zlib/Release"
    },
    DebugLibrary = { "assimp-vc143-mtd", "zlibstaticd" },
    ReleaseLibrary = { "assimp-vc143-mt", "zlibstatic" }
}

LibImPlot = {
    Name = "implot",
    Path = DependenciesRoot .. "implot/",
    Includes = DependenciesRoot .. "implot/",
    Library = "implot",
    Files = {
        DependenciesRoot .. "implot/implot.h",
        DependenciesRoot .. "implot/implot.cpp",
        DependenciesRoot .. "implot/implot_internal.h",
        DependenciesRoot .. "implot/implot_items.cpp",
        DependenciesRoot .. "implot/implot_demo.cpp"
    }
}

LibImgui = {
    Name = "imgui",
    Path = DependenciesRoot .. "imgui/",
    Includes = {
        DependenciesRoot .. "imgui/",
        DependenciesRoot .. "SDL2/SDL2-2.24.1/include",
        DependenciesRoot .. "SDL2/SDL2-2.24.1/include/SDL2"
    },
    Library = "imgui",
    Files = {
        DependenciesRoot .. "imgui/imgui.h",
        DependenciesRoot .. "imgui/imgui.cpp",
        DependenciesRoot .. "imgui/imgui_demo.cpp",
        DependenciesRoot .. "imgui/imgui_draw.cpp",
        DependenciesRoot .. "imgui/imgui_internal.h",
        DependenciesRoot .. "imgui/imgui_tables.cpp",
        DependenciesRoot .. "imgui/imgui_widgets.cpp",
        DependenciesRoot .. "imgui/imgui_rectpack.h",
        DependenciesRoot .. "imgui/imstb_rectpack.h",
        DependenciesRoot .. "imgui/imstb_textedit.h",
        DependenciesRoot .. "imgui/imstb_truetype.h",
        DependenciesRoot .. "imgui/imconfig.h",
        DependenciesRoot .. "imgui/misc/debuggers/imgui.natvis",
        DependenciesRoot .. "imgui/backends/imgui_impl_dx11.h",
        DependenciesRoot .. "imgui/backends/imgui_impl_dx11.cpp",
        DependenciesRoot .. "imgui/backends/imgui_impl_sdl.h",
        DependenciesRoot .. "imgui/backends/imgui_impl_sdl.cpp",
        DependenciesRoot .. "imgui/backends/imgui_impl_win32.h",
        DependenciesRoot .. "imgui/backends/imgui_impl_win32.cpp"
    }
}

LibSDL2 = {
    Name = "SDL2",
    Path = DependenciesRoot .. "SDL2/SDL2-2.24.1/",
    Includes = {
        DependenciesRoot .. "SDL2/SDL2-2.24.1/include",
        DependenciesRoot .. "SDL2/SDL2-2.24.1/include/SDL2"
    },
    LibDirs = DependenciesRoot .. "SDL2/SDL2-2.24.1/lib/x64",
    -- SDL2main provides the real main() that calls our SDL_main (SDL.h renames main)
    Library = { "SDL2", "SDL2main" },
    RuntimeFiles = { DependenciesRoot .. "SDL2/SDL2-2.24.1/lib/x64/SDL2.dll" }
}

LibHlslpp = {
    Name = "hlslpp",
    Path = DependenciesRoot .. "hlslpp/",
    Includes = DependenciesRoot .. "hlslpp/include",
}

LibRapidYaml = {
    Name = "rapidyaml",
    Path = DependenciesRoot .. "rapidyaml/",
    Includes = DependenciesRoot .. "rapidyaml/",
}

LibBox2D = {
    Name = "box2d",
    Path = DependenciesRoot .. "box2d/",
    Includes = DependenciesRoot .. "box2d/include",
    DebugLibDirs = DependenciesRoot .. "box2d/build/bin/Debug",
    ReleaseLibDirs = {
        DependenciesRoot .. "box2d/build/bin/Release",
        DependenciesRoot .. "box2d/bin"
    },
    Library = "box2d"
}

LibFmt = {
    Name = "fmt",
    Path = DependenciesRoot .. "fmt/",
    Includes = DependenciesRoot .. "fmt/include",
    DebugLibDirs = "build/fmt/x64/Debug",
    ReleaseLibDirs = "build/fmt/x64/Release",
    DebugLibrary = "fmtd",
    ReleaseLibrary = "fmt"
}

LibEnkiTS = {
    Name = "EnkiTS",
    Library = "EnkiTS",
    Path = DependenciesRoot .. "EnkiTS/",
    Includes = DependenciesRoot .. "EnkiTS/src",
    Files = {
        DependenciesRoot .. "EnkiTS/src/**.h",
        DependenciesRoot .. "EnkiTS/src/**.cpp"
    }
}

-- Tracy profiler client (git submodule, pinned to a release tag; the viewer must be the same version).
-- TracyClient.cpp is a unity file that pulls in the whole client, so it is the only source to compile.
-- The defines must match in every project that includes Tracy headers, so they go through LinkLibrary/AddLibraryIncludes.
--   TRACY_ENABLE    compiles the instrumentation in (remove it to turn every zone into a no-op)
--   TRACY_ON_DEMAND only collects while the viewer is connected, so memory does not grow when nobody is profiling
LibTracy = {
    Name = "Tracy",
    Path = DependenciesRoot .. "tracy/",
    Includes = DependenciesRoot .. "tracy/public",
    Library = "Tracy",
    Defines = { "TRACY_ENABLE", "TRACY_ON_DEMAND" },
    Files = {
        DependenciesRoot .. "tracy/public/TracyClient.cpp"
    }
}

LibDirectXTK = {
    Name = "DirectXTK",
    Path = DependenciesRoot .. "DirectXTK/",
    Includes = DependenciesRoot .. "DirectXTK/Inc",
    DebugLibDirs = DependenciesRoot .. "DirectXTK/Bin/Desktop_2022/x64/Debug",
    ReleaseLibDirs = DependenciesRoot .. "DirectXTK/Bin/Desktop_2022/x64/Release",
    Library = "DirectXTK"
}

function LinkLibrary(Library)
    if Library.Includes ~= nil then
        includedirs { Library.Includes }
    end
    if Library.LibDirs ~= nil then
        libdirs { Library.LibDirs }
    end
    if Library.Defines ~= nil then
        defines { Library.Defines }
    end
    if Library.Library ~= nil then
        links { Library.Library }
    end

    filter "configurations:Debug"
        if Library.DebugLibDirs ~= nil then
            libdirs { Library.DebugLibDirs }
        end
        if Library.DebugLibrary ~= nil then
            links { Library.DebugLibrary }
        end

    filter "configurations:Release"
        if Library.ReleaseLibDirs ~= nil then
            libdirs { Library.ReleaseLibDirs }
        end
        if Library.ReleaseLibrary ~= nil then
            links { Library.ReleaseLibrary }
        end

    filter {}
end

function AddLibraryIncludes(Library)
    if Library.Includes ~= nil then
        includedirs { Library.Includes }
    end
    if Library.Defines ~= nil then
        defines { Library.Defines }
    end
end

function LibraryProject(Library)
    project(Library.Name)
        location (ProjectsDir or "build/projects")
        kind "StaticLib"
        language "C++"
        warnings "Off"
        files { Library.Files }
        includedirs { Library.Includes }
        defines { Library.Defines }
        filter {}
end

-- Windows SDK libs needed by D3D11/DXGI/D2D/Media Foundation code (mirrors Sharpmake's LibraryFiles)
WindowsSystemLibs = {
    "dxgi", "d2d1", "WindowsCodecs", "dwrite", "d3d11", "d3dcompiler",
    "Propsys", "mfplat", "mfreadwrite", "mfuuid", "XAudio2", "dxguid", "Winmm",
    "comdlg32", "shell32", "advapi32", "user32", "gdi32", "ole32"
}

-- Copies a library's runtime DLLs next to the target executable
function CopyRuntimeFiles(Library)
    for _, file in ipairs(Library.RuntimeFiles or {}) do
        local src = path.getabsolute(file)
        local dst = RepoRoot .. "/" .. BuildDir .. "/bin/%{prj.name}/%{cfg.buildcfg}"
        postbuildcommands { "{COPYFILE} \"" .. src .. "\" \"" .. dst .. "\"" }
    end
end