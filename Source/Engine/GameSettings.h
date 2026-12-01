#pragma once

#include "core/Types/TypeManager.h"

struct GameCfg final
{
    CLASS_BASE(GameCfg);

    GameCfg();
    ~GameCfg();

    enum class FullScreenMode
    {
        Windowed,
        BorderlessWindowed,
        Fullscreen
    };

    enum class WindowFlags : u32
    {
        None = 0,
        StartMaximized = 1,
        EnableVSync = 2,
    };

    FullScreenMode fullscreen_mode = FullScreenMode::Windowed;
    std::string window_title = "Game Engine";
    u32 window_width = 853;
    u32 window_height = 480;
    WindowFlags window_flags = WindowFlags::EnableVSync;
};

ENUM_BITFLAGS(GameCfg::WindowFlags);
