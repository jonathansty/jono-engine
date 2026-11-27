#pragma once

#include "GameSettings.h"

struct SDL_Window;

class ENGINE_API EngineWindow
{
public:
    EngineWindow() = default;
    ~EngineWindow();

    EngineWindow(const EngineWindow&) = delete;
    EngineWindow& operator=(const EngineWindow&) = delete;

    bool Create(GameCfg const& gameCfg);
    void Destroy();

    void RefreshState();

    SDL_Window* GetNativeHandle() const { return m_Window; }

    string const& GetTitle() const { return m_Title; }
    s32 GetWidth() const { return m_Width; }
    s32 GetHeight() const { return m_Height; }

private:
    SDL_Window* m_Window = nullptr;

    string m_Title;
    s32 m_Width = 0;
    s32 m_Height = 0;
};
