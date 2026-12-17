#pragma once

#include "IEditorHost.h"
#include "cli/CommandLine.h"
#include "core/Types/TypeManager.h"

#include <memory>

struct ENGINE_API IEngineLoop
{
    virtual ~IEngineLoop() = default;

    virtual int run(Cli::CommandLine cmd_line = {}) = 0;

    virtual void startup() = 0;
    virtual void update(f64 dt) = 0;
    virtual void shutdown() = 0;
};

class ENGINE_API EngineLoop : public IEngineLoop
{
    CLASS_BASE(EngineLoop)

public:
    EngineLoop() = default;
    EngineLoop(char const* game_type);

    void set_editor_host(std::unique_ptr<IEditorHost> editor_host);

    int run(Cli::CommandLine cmd_line = {}) override;

    void startup() override;
    void update(f64 dt) override;
    void shutdown() override;

    EngineLoop& operator=(EngineLoop const&) = delete;
    EngineLoop(EngineLoop const&) = delete;

private:
    class GameEngine* m_engine = nullptr;
    std::string m_game_type;
    std::unique_ptr<IEditorHost> m_editor_host;

    bool m_is_running = false;
};

class EditorLoop final : public EngineLoop
{
    CLASS(EditorLoop, EngineLoop)

public:
    void update(f64 dt) override;
};
