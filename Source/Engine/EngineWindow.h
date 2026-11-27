#pragma once

#include "GameSettings.h"

struct SDL_Window;

class ENGINE_API EngineWindow final
{
public:
    EngineWindow() = default;
    ~EngineWindow();

    EngineWindow(EngineWindow const&) = delete;
    EngineWindow& operator=(EngineWindow const&) = delete;

    bool create(GameCfg const& game_cfg);
    void destroy();

    void refresh_state();

    SDL_Window* get_native_handle() const { return m_window; }

    std::string const& get_title() const { return m_title; }
    s32 get_width() const { return m_width; }
    s32 get_height() const { return m_height; }

private:
    SDL_Window* m_window = nullptr;

    std::string m_title;
    s32 m_width = 0;
    s32 m_height = 0;
};
