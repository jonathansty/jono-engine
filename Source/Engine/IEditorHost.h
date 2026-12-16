#pragma once

class GameEngine;

struct ENGINE_API IEditorHost
{
    virtual ~IEditorHost() = default;

    virtual void on_startup(GameEngine& engine) {}
    virtual void on_shutdown(GameEngine& engine) {}
    virtual void on_update(GameEngine& engine, f64 dt) {}
    virtual void on_build_ui(GameEngine& engine) = 0;

    // Controls whether GameEngine steps game simulation and physics this frame.
    virtual bool should_step_simulation() const { return true; }

    // Requests a single fixed-timestep simulation step (e.g. while Paused).
    virtual bool consume_step_request() { return false; }
};
