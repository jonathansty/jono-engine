#include "engine.pch.h"
#include "GameSettings.h"

#include "Types/FileStream.h"

REGISTER_TYPE_WITH_FIELDS("/Types/Core/GameCfg", GameCfg, [](TypeBuilder<GameCfg>& builder)
    {
        builder.field("WindowTitle", &GameCfg::window_title)
            .field("WindowWidth", &GameCfg::window_width)
            .field("WindowHeight", &GameCfg::window_height)
            .field("FullScreenMode", &GameCfg::fullscreen_mode)
            .field("WindowFlags", &GameCfg::window_flags);
    });

GameCfg::GameCfg()
  : fullscreen_mode(FullScreenMode::Windowed)
  , window_title("Game Engine")
  , window_width(853)
  , window_height(480)
  , window_flags(WindowFlags::EnableVSync)
{
}

GameCfg::~GameCfg() = default;

SERIALIZE_FN(GameCfg)
{
    TypeManager::serialize_fields(get_static_type(), file_stream, this);
}
