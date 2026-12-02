#include "pathfindingtest.pch.h"

// Different Games
#include "PathFindingGame.h"
#include "GlobalContext.h"

int main(int argcs, char** argvs)
{
    unique_ptr<AbstractGame> game_ptr = unique_ptr<AbstractGame>(get_global_context()->m_type_manager->create_object<PathFindingGame>(PathFindingGame::get_static_type()));

    auto cmd = Cli::parse(argvs, argcs);
    return GameEngine::run(nullptr, cmd, 1, std::move(game_ptr));
}
