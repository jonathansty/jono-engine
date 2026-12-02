#pragma once

#include "PrecisionTimer.h"

#include "Graphics/RenderInterface.h"

#include <d3d11.h>
#include <tracy/TracyD3D11.hpp>

namespace Perf
{

inline void sleep(u32 ms)
{
    Sleep(ms);
}

// Blog post talking about the inaccuracy of the windows sleep function and how they arrived at this solution
// https://blat-blatnik.github.io/computerBear/making-accurate-sleep-function/
ENGINE_API void precise_sleep(f64 seconds);

// Number of frames of GPU queries kept in flight. Reading a frame's queries only happens once the GPU reports them done,
// so this has to cover the frames the CPU can run ahead of the GPU: DXGI's default maximum frame latency (3) plus the
// frame currently being recorded.
constexpr u32 c_frames_in_flight = 4;

// Timings of one frame, read back from the GPU a few frames after it was submitted.
struct FrameTiming
{
    s64 frame = 0;      // Frame number (see get_frame_count) the timings belong to
    f64 gpu_ms = 0.0;   // GPU time between the begin_frame and end_frame timestamps
    f64 cpu_ms = 0.0;   // CPU time spent between begin_frame and end_frame on the graphics thread
};

// Creates the per-frame query objects
void initialize(ComPtr<ID3D11Device> const& device);

// Frees the query objects and the Tracy GPU context. Call after the graphics thread has stopped.
void shutdown();

// Begins the disjoint query and writes the frame's begin timestamp. Graphics thread only: also creates the Tracy GPU
// context on first use.
void begin_frame(RenderContext& ctx);

// Writes the frame's end timestamp, ends the disjoint query and hands finished Tracy GPU timestamps to the profiler
// (call after present)
void end_frame(RenderContext& ctx);

// Tracy GPU context for the immediate context, or null before the first begin_frame. Graphics thread only.
TracyD3D11Ctx get_gpu_profiler_context();

// Reads back every submitted frame the GPU has finished, without waiting or flushing. Returns true and fills `timing`
// with the newest finished frame when at least one frame with valid timestamps was read. Graphics thread only.
bool collect_frame_timing(ID3D11DeviceContext* ctx, FrameTiming& timing);

// Retrieves the amount of frames tracked in our perf layer
s64 get_frame_count();

// Frames whose queries were reused before the GPU had finished them (their timings are lost). Should stay 0 unless
// the GPU falls more than c_frames_in_flight frames behind.
s64 get_dropped_frame_count();

// ---------------------------------------------------------------------------------
// Debug
// ---------------------------------------------------------------------------------

#define ENABLE_PROFILING

#ifdef ENABLE_PROFILING
class ScopedGPUEvent final
{
public:
    ScopedGPUEvent(RenderContext* ctx, std::string_view name);
    ~ScopedGPUEvent();

    ScopedGPUEvent(ScopedGPUEvent const&) = delete;
    ScopedGPUEvent& operator=(ScopedGPUEvent const&) = delete;

private:
    std::string_view m_name;
    RenderContext* m_ctx = nullptr;
};

#ifdef TRACY_ENABLE
// Scoped Tracy GPU zone (D3D11 timestamp queries). Inactive until the GPU context exists; the name is copied.
// Uses the S variant directly: in Tracy v0.15.0 TracyD3D11ZoneTransient passes a stray `cmdList` argument whenever
// TRACY_CALLSTACK is defined (Tracy.hpp defaults it to 0), so the plain macro does not compile on Windows.
#define JONO_GPU_EVENT(name) \
    TracyD3D11ZoneTransientS(::Perf::get_gpu_profiler_context(), JONO_CONCAT(jono_gpu_zone_, __LINE__), name, TRACY_CALLSTACK, ::Perf::get_gpu_profiler_context() != nullptr)
#else
#define JONO_GPU_EVENT(name)
#endif

// CPU zone + GPU zone in Tracy, plus a debug event for RenderDoc/PIX. Graphics thread only.
#define COMBINE1(X, Y) X##Y // helper macro
#define COMBINE(X, Y) COMBINE1(X, Y)
#define GPU_SCOPED_EVENT(ctx, name) \
    JONO_EVENT_DYNAMIC(name);       \
    JONO_GPU_EVENT(name);           \
    Perf::ScopedGPUEvent COMBINE(perf_event, __LINE__) = Perf::ScopedGPUEvent((ctx), name)
#define GPU_MARKER(ctx, name) (ctx)->set_debug_marker(name);
#else
#define GPU_SCOPED_EVENT(ctx, name)
#define GPU_MARKER(ctx, name)
#endif

} // namespace Perf
