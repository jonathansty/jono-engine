#pragma once

class PhysicsActor;

struct GameCfg;
struct EngineCfg;

#include "core/Types/TypeManager.h" // CLASS_BASE (used to arrive transitively via the D3D11 render interface)

class AbstractGame
{
public:
    CLASS_BASE(AbstractGame)

    AbstractGame() = default;
    virtual ~AbstractGame() = default;

    AbstractGame(AbstractGame const&) = delete;
    AbstractGame& operator=(AbstractGame const&) = delete;

    virtual void configure_engine(EngineCfg&) {}
    virtual void configure_game(GameCfg& game_settings) { UNREFERENCED_PARAMETER(game_settings); }

    virtual void on_startup() {}
    virtual void on_shutdown() {}
    virtual void on_update(f64 delta_time) { UNREFERENCED_PARAMETER(delta_time); }
    virtual void on_debug_ui() {}
};
