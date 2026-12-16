#pragma once

#include "PrecisionTimer.h"

#include <source_location>

// GPU timestamps and debug labels over the RHI (gfx::ITimestampPool + ICommandBuffer::push/pop/insert_debug_label).
// With TRACY_ENABLE, GPU_SCOPED_EVENT also sends a GPU zone to Tracy (one Tracy GPU context fed by RHI timestamps).

namespace Graphics
{
struct RenderContext;
}

namespace Perf
{

inline void sleep(u32 ms)
{
    Sleep(ms);
}

// Blog post talking about the inaccuracy of the windows sleep function and how they arrived at this solution
// https://blat-blatnik.github.io/computerBear/making-accurate-sleep-function/
ENGINE_API void precise_sleep(f64 seconds);

// Number of frames of GPU timings kept in flight. Reading a frame's timings only happens once the GPU reports them done,
// so this has to cover the frames the CPU can run ahead of the GPU.
constexpr u32 c_frames_in_flight = 4;

// Timings of one frame, read back from the GPU a few frames after it was submitted.
struct FrameTiming
{
    s64 frame = 0;      // Frame number (see get_frame_count) the timings belong to
    f64 gpu_ms = 0.0;   // GPU time between the begin_frame and end_frame timestamps
    f64 cpu_ms = 0.0;   // CPU time spent between begin_frame and end_frame on the graphics thread
};

// Creates the per-frame timing objects and the Tracy GPU context. Submits one command buffer and waits for it, so call
// it while nothing else records or submits on the RHI (start-up, before the graphics thread's first frame).
void initialize();

// Frees the timing objects. Call after the graphics thread has stopped.
void shutdown();

// Starts the frame's CPU timer and writes the frame's begin timestamp. Graphics thread only.
void begin_frame(Graphics::RenderContext& ctx);

// Stops the frame's CPU timer and writes the frame's end timestamp (call before device.end_frame()).
void end_frame(Graphics::RenderContext& ctx);

// Reads back finished frames. Returns true and fills `timing` with the newest finished frame when one was read.
// Graphics thread only.
bool collect_frame_timing(FrameTiming& timing);

// Retrieves the amount of frames tracked in our perf layer
s64 get_frame_count();

// Frames whose timings were lost because the GPU fell too far behind.
s64 get_dropped_frame_count();

// ---------------------------------------------------------------------------------
// Debug
// ---------------------------------------------------------------------------------

#define ENABLE_PROFILING

#ifdef ENABLE_PROFILING
// Debug label for RenderDoc + a Tracy GPU zone. `name` must stay alive until the scope ends (Tracy copies it at once).
// `location` defaults to the caller, which Tracy shows as the zone's source.
class ScopedGPUEvent final
{
public:
    ScopedGPUEvent(Graphics::RenderContext* ctx,
                   std::string_view name,
                   std::source_location location = std::source_location::current());
    ~ScopedGPUEvent();

    ScopedGPUEvent(ScopedGPUEvent const&) = delete;
    ScopedGPUEvent& operator=(ScopedGPUEvent const&) = delete;

private:
    std::string_view m_name;
    Graphics::RenderContext* m_ctx = nullptr;
    bool m_tracy_zone = false; // a Tracy GPU zone was opened (viewer connected, query space left)
};

// CPU zone + Tracy GPU zone + debug label for RenderDoc. Graphics thread only, between begin_frame and end_frame.
#define COMBINE1(X, Y) X##Y // helper macro
#define COMBINE(X, Y) COMBINE1(X, Y)
#define GPU_SCOPED_EVENT(ctx, name) \
    JONO_EVENT_DYNAMIC(name);       \
    Perf::ScopedGPUEvent COMBINE(perf_event, __LINE__) = Perf::ScopedGPUEvent((ctx), name)
#define GPU_MARKER(ctx, name)                                     \
    do                                                            \
    {                                                             \
        if (auto* _perf_ctx = (ctx))                              \
        {                                                         \
            _perf_ctx->cmd.insert_debug_label(name);              \
        }                                                         \
    } while (false)
#else
#define GPU_SCOPED_EVENT(ctx, name)
#define GPU_MARKER(ctx, name)
#endif

} // namespace Perf
