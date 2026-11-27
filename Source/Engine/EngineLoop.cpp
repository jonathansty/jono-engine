#include "engine.pch.h"
#include "EngineLoop.h"
#include "AbstractGame.h"
#include "GameEngine.h"

REGISTER_TYPE("/Types/EngineLoop", EngineLoop);
REGISTER_TYPE("/Types/EditorLoop", EditorLoop);

SERIALIZE_FN(EngineLoop) {}
SERIALIZE_FN(EditorLoop) {}

int EngineLoop::run(Cli::CommandLine cmd_line)
{
    Cli::set(cmd_line);

    MemoryTracker::init();

    // Create global singletons
    // #TODO: Get rid of GameEngine instance
    GameEngine::create();
    m_engine = GameEngine::instance();

    // Bind singletons to our global context
    GlobalContext* ctx = get_global_context();
    ctx->m_type_manager = TypeManager::instance();

    // Construct the game from type
    AbstractGame* raw_game = ctx->m_type_manager->create_object<AbstractGame>(m_game_type);
    m_engine->m_game = std::unique_ptr<AbstractGame>(raw_game);
    m_engine->m_command_line = cmd_line;

    startup();

    PrecisionTimer frame_timer{};
    f64 time_elapsed = 0.0;

    while (m_engine->m_is_running)
    {
        f64 delta = frame_timer.get_delta_time();
        frame_timer.start();

        update(delta);

        // Update CPU only timings
        {
            JONO_EVENT("FrameLimiter");

            EngineCfg const& cfg = m_engine->m_engine_cfg;
            if (cfg.max_frametime > 0.0)
            {
                f64 target_time_ms = cfg.max_frametime;

                // Get the current frame time
                f64 framet = frame_timer.get_delta_time();
                f64 time_to_sleep = target_time_ms - framet;

                Perf::precise_sleep(time_to_sleep);
            }
        }

        frame_timer.stop();
        time_elapsed += frame_timer.get_delta_time();
    }

    shutdown();
    return 0;
}

void EngineLoop::startup()
{
    // #TODO: Should we have some kind of base game? Or drive the game modes in a different way with engine features?
    m_engine->startup();
}

void EngineLoop::update(f64 dt)
{
    m_engine->update(dt);
}

void EngineLoop::shutdown()
{
    m_engine->shutdown();
}

EngineLoop::EngineLoop(char const* game_type)
  : m_engine(nullptr)
  , m_game_type(game_type)
  , m_is_running(false)
{
}

EngineLoop::EngineLoop()
  : m_engine(nullptr)
  , m_game_type()
  , m_is_running(false)
{
}

void EditorLoop::update(f64 dt)
{
    // #TODO: Implement pre-update

    Super::update(dt);

    // #TODO: Implement post-update
}
