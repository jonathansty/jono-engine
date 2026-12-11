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

    // Allow 3D rendering
    bool use_d3d = true;
    MSAAMode msaa = MSAAMode::Off;

    f64 max_frametime = 0.0;

    // Unused since the Vulkan port (kept because it is serialized in Engine.cfg): the CPU is at most g_maxFramesInFlight
    // (2) frames ahead of the GPU, fixed in the RHI. See GpuDevice::wait_for_frame_slot.
    u32 max_frame_latency = 3;

    GraphicsSettings graphics_settings;

    std::vector<u32> values;
};
