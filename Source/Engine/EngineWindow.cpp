#include "engine.pch.h"
#include "EngineWindow.h"

struct EditorWindowData
{
    ImVec2ih position;
    ImVec2ih size;

    bool maximized = false;
};

static EditorWindowData g_WindowData;

static void RegisterEditorWindowSettings()
{
    // Setup custom handler for IMGUI to store our window dimensions, position and state.
    ImGuiIO& io = ImGui::GetIO();
    ImGuiSettingsHandler handler;
    handler.TypeName = "Editor";
    handler.TypeHash = ImHashStr("Editor");
    handler.UserData = nullptr;
    handler.ReadOpenFn = [](ImGuiContext* ctx, ImGuiSettingsHandler* handler, const char* name) -> void*
    {
        return &g_WindowData;
    };
    handler.ReadLineFn = [](ImGuiContext* ctx, ImGuiSettingsHandler* handler, void* entry, const char* line)
    {
        EditorWindowData* data = (EditorWindowData*)entry;
        int x, y;
        if (sscanf_s(line, "Pos=%i,%i", &x, &y) == 2)
        {
            data->position = ImVec2ih((short)x, (short)y);
        }
        else if (sscanf_s(line, "Size=%i,%i", &x, &y) == 2)
        {
            data->size = ImVec2ih((short)x, (short)y);
        }
        else if (sscanf_s(line, "Maximized=%i", &x) == 1)
        {
            data->maximized = (bool)x;
        }
    };
    handler.WriteAllFn = [](ImGuiContext* ctx, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buf)
    {
        const char* settingsName = "WindowData";
        buf->appendf("[%s][%s]\n", handler->TypeName, settingsName);
        buf->appendf("Pos=%d,%d\n", g_WindowData.position.x, g_WindowData.position.y);
        buf->appendf("Size=%d,%d\n", g_WindowData.size.x, g_WindowData.size.y);
        buf->appendf("Maximized=%d\n", g_WindowData.maximized ? 1 : 0);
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
    Destroy();
}

bool EngineWindow::Create(GameCfg const& gameCfg)
{
    m_Title = gameCfg.m_WindowTitle;
    m_Width = static_cast<s32>(gameCfg.m_WindowWidth);
    m_Height = static_cast<s32>(gameCfg.m_WindowHeight);

    int x = (GetSystemMetrics(SM_CXSCREEN) - m_Width) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - m_Height) / 2;

    g_WindowData.position = ImVec2ih((short)x, (short)y);
    g_WindowData.size = ImVec2ih((short)m_Width, (short)m_Height);
    g_WindowData.maximized = false;

    RegisterEditorWindowSettings();

    u32 flags = SDL_WINDOW_RESIZABLE;
    if ((gameCfg.m_WindowFlags & GameCfg::WindowFlags::StartMaximized) || g_WindowData.maximized)
    {
        flags |= SDL_WINDOW_MAXIMIZED;
    }

    m_Window = SDL_CreateWindow(m_Title.c_str(), g_WindowData.position.x, g_WindowData.position.y, g_WindowData.size.x, g_WindowData.size.y, flags);
    if (!m_Window)
    {
        FAILMSG("Failed to create the SDL window.");
        return false;
    }

    RefreshState();
    return true;
}

void EngineWindow::Destroy()
{
    if (m_Window)
    {
        SDL_DestroyWindow(m_Window);
        m_Window = nullptr;
    }
}

void EngineWindow::RefreshState()
{
    if (!m_Window)
    {
        return;
    }

    SDL_GetWindowSize(m_Window, &m_Width, &m_Height);

    int x, y;
    SDL_GetWindowPosition(m_Window, &x, &y);

    u32 flags = SDL_GetWindowFlags(m_Window);

    g_WindowData.size = ImVec2ih((short)m_Width, (short)m_Height);
    g_WindowData.position = ImVec2ih((short)x, (short)y);
    g_WindowData.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
}
