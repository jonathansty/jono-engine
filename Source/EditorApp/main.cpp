#include "Editor/editor.pch.h"

#include "Editor/EditorHost.h"
#include "Engine/EngineLoop.h"
#include "Engine/GameEngine.h"

int main(int argcs, char** argvs)
{
    Cli::CommandLine cmd = Cli::parse(argvs, argcs);

    std::string game_type;
    if (Cli::get_string(cmd, "game", game_type) && !game_type.empty() && game_type[0] != '/')
    {
        game_type = "/Types/Games/" + game_type;
    }

    std::string scene_path = "res:/Scenes/default.scene";
    Cli::get_string(cmd, "scene", scene_path);

    auto editor_host = std::make_unique<EditorHost>(scene_path);
    std::string switch_scene_path;
    if (Cli::get_string(cmd, "test-switch-scene", switch_scene_path) && !switch_scene_path.empty())
    {
        editor_host->set_test_switch_scene(std::move(switch_scene_path));
    }

    EngineLoop loop(game_type.c_str());
    loop.set_editor_host(std::move(editor_host));
    return loop.run(cmd);
}
