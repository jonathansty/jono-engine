#include "SceneViewer.pch.h"

// Different Games
#include "GameTest2D.h"
#include "SceneViewer.h"
#include "Memory.h"

#include "Graphics/ShaderCompiler.h"
#include "EngineLoop.h"

#define USE_ENGINE_LOOP

int main(int argcs, char** argvs)
{
#ifdef USE_ENGINE_LOOP
    const char* c_game_type = "/Types/Games/SceneViewer";
    EngineLoop engine(c_game_type);

    Cli::CommandLine cmd = Cli::parse(argvs, argcs);
    return engine.Run(cmd);
#else

    MemoryTracker::init();

    // Parses the command line for use with the game engine
    Cli::CommandLine cmd = Cli::parse(argvs, argcs);

    // Allows booting different game classes compiled into the executable
    std::unique_ptr<AbstractGame> game_ptr;

    if (Cli::has_arg(cmd, "game"))
    {
        std::string game;
        Cli::get_string(cmd, "game", game);

#if FEATURE_D2D
        if (game.compare("2DTest"))
        {
            game_ptr = std::make_unique<GameTest2D>();
        }
#endif
    }

    // If no game was specified fallback to the sceneviewer.
    if (game_ptr == nullptr)
    {
        std::string scene;
        Cli::get_string(cmd, "scene", scene);

        game_ptr = std::make_unique<SceneViewer>(scene);
    }

    int result = GameEngine::Run(NULL, cmd, 1, std::move(game_ptr));

    get_memory_tracker()->dump_leak_info();
    return result;
#endif
}
