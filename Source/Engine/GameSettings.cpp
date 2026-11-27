#include "engine.pch.h"
#include "GameSettings.h"

#include "Types/FileStream.h"

REGISTER_TYPE("/Types/Core/GameCfg", GameCfg)

GameCfg::GameCfg()
  : fullscreen_mode(FullScreenMode::Windowed)
  , window_title("Game Engine")
  , window_width(853)
  , window_height(480)
  , window_flags(WindowFlags::EnableVSync)
{
}

GameCfg::~GameCfg()
{
}

SERIALIZE_FN(GameCfg)
{
    file_stream->read_property<std::string>("WindowTitle", window_title);
    file_stream->read_property<u32>("WindowWidth", window_width);
    file_stream->read_property<u32>("WindowHeight", window_height);
}
