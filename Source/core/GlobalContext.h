#pragma once

namespace IO
{
class IPlatformIO;
}

namespace Graphics
{
class GpuDevice;
}

namespace enki
{
class TaskScheduler;
}

struct GlobalContext
{
    enki::TaskScheduler* m_task_scheduler = nullptr;
    IO::IPlatformIO* m_platform_io = nullptr;
    class GameEngine* m_engine = nullptr;
    class InputManager* m_input_manager = nullptr;
    class AbstractGame* m_game = nullptr;
    class GraphicsThread* m_graphics_thread = nullptr;
    class TypeManager* m_type_manager = nullptr;
    Graphics::GpuDevice* m_gpu_device = nullptr;
};
extern CORE_API GlobalContext* get_global_context();

inline class InputManager* get_input_manager()
{
    return get_global_context()->m_input_manager;
}
inline class GraphicsThread* get_graphics_thread()
{
    return get_global_context()->m_graphics_thread;
}
inline Graphics::GpuDevice* get_gpu_device()
{
    return get_global_context()->m_gpu_device;
}
inline class GameEngine* get_game_engine()
{
    return get_global_context()->m_engine;
}

inline IO::IPlatformIO* get_platform_io()
{
    assert(get_global_context()->m_platform_io);
    return get_global_context()->m_platform_io;
}
