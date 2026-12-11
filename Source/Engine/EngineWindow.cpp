#include "engine.pch.h"
#include "EngineWindow.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <imgui.h>
#include <imgui_internal.h>

struct EditorWindowData
{
    ImVec2ih position;
    ImVec2ih size;

    bool maximized = false;
};

static EditorWindowData s_window_data;

static void register_editor_window_settings()
{
    // Setup custom handler for IMGUI to store our window dimensions, position and state.
    ImGuiIO& io = ImGui::GetIO();
    ImGuiSettingsHandler handler;
    handler.TypeName = "Editor";
    handler.TypeHash = ImHashStr("Editor");
    handler.UserData = nullptr;
    handler.ReadOpenFn = [](ImGuiContext* ctx, ImGuiSettingsHandler* handler, char const* name) -> void*
    {
        return &s_window_data;
    };
    handler.ReadLineFn = [](ImGuiContext* ctx, ImGuiSettingsHandler* handler, void* entry, char const* line)
    {
        EditorWindowData* data = static_cast<EditorWindowData*>(entry);
        int x = 0;
        int y = 0;
        if (std::sscanf(line, "Pos=%i,%i", &x, &y) == 2)
        {
            data->position = ImVec2ih(static_cast<short>(x), static_cast<short>(y));
        }
        else if (std::sscanf(line, "Size=%i,%i", &x, &y) == 2)
        {
            data->size = ImVec2ih(static_cast<short>(x), static_cast<short>(y));
        }
        else if (std::sscanf(line, "Maximized=%i", &x) == 1)
        {
            data->maximized = (x != 0);
        }
    };
    handler.WriteAllFn = [](ImGuiContext* ctx, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buf)
    {
        char const* settings_name = "WindowData";
        buf->appendf("[%s][%s]\n", handler->TypeName, settings_name);
        buf->appendf("Pos=%d,%d\n", s_window_data.position.x, s_window_data.position.y);
        buf->appendf("Size=%d,%d\n", s_window_data.size.x, s_window_data.size.y);
        buf->appendf("Maximized=%d\n", s_window_data.maximized ? 1 : 0);
        buf->append("\n");
    };

    ImGui::GetCurrentContext()->SettingsHandlers.push_back(handler);

    if (io.IniFilename)
    {
        ImGui::LoadIniSettingsFromDisk(io.IniFilename);
    }
}

EngineWindow::~EngineWindow()
{
    destroy();
}

bool EngineWindow::create(GameCfg const& game_cfg)
{
    m_title = game_cfg.window_title;
    m_width = static_cast<s32>(game_cfg.window_width);
    m_height = static_cast<s32>(game_cfg.window_height);

    int x = (GetSystemMetrics(SM_CXSCREEN) - m_width) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - m_height) / 2;

    s_window_data.position = ImVec2ih(static_cast<short>(x), static_cast<short>(y));
    s_window_data.size = ImVec2ih(static_cast<short>(m_width), static_cast<short>(m_height));
    s_window_data.maximized = false;

    register_editor_window_settings();

    // SDL_WINDOW_VULKAN: the RHI creates its VkSurfaceKHR from this window (GpuDevice::init)
    u32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN;
    if (any(game_cfg.window_flags & GameCfg::WindowFlags::StartMaximized) || s_window_data.maximized)
    {
        flags |= SDL_WINDOW_MAXIMIZED;
    }

    m_window = SDL_CreateWindow(m_title.c_str(), s_window_data.position.x, s_window_data.position.y, s_window_data.size.x, s_window_data.size.y, flags);
    if (!m_window)
    {
        FAILMSG("Failed to create the SDL window.");
        return false;
    }

    refresh_state();
    return true;
}

void EngineWindow::destroy()
{
    if (m_window)
    {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
    }
}

void EngineWindow::refresh_state()
{
    if (!m_window)
    {
        return;
    }

    SDL_GetWindowSize(m_window, &m_width, &m_height);

    int x = 0;
    int y = 0;
    SDL_GetWindowPosition(m_window, &x, &y);

    u32 flags = SDL_GetWindowFlags(m_window);

    s_window_data.size = ImVec2ih(static_cast<short>(m_width), static_cast<short>(m_height));
    s_window_data.position = ImVec2ih(static_cast<short>(x), static_cast<short>(y));
    s_window_data.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
}
