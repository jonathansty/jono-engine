#pragma once

#include "core/Types/TypeManager.h"

enum class MSAAMode
{
    Off,
    Msaa2x,
    Msaa4x,
};

struct GraphicsSettings
{
    CLASS_BASE(GraphicsSettings)

    u32 foo = 0;
};

struct EngineCfg
{
    CLASS_BASE(EngineCfg);

    // Allow 2D rendering
    bool use_d2d = false;
    bool use_d2d_aa = false;

    // Allow 3D rendering
    bool use_d3d = true;
    MSAAMode msaa = MSAAMode::Off;

    f64 max_frametime = 0.0;

    // Frames the CPU may queue ahead of the GPU (1..16). 3 is DXGI's default; the editor forces 1 for lower input latency.
    u32 max_frame_latency = 3;

    GraphicsSettings graphics_settings;

    std::vector<u32> values;
};
