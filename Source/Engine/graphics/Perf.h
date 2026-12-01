#pragma once

#include "PrecisionTimer.h"

#include "Graphics/RenderInterface.h"

namespace Perf
{

inline void sleep(u32 ms)
{
    Sleep(ms);
}

// Blog post talking about the inaccuracy of the windows sleep function and how they arrived at this solution
// https://blat-blatnik.github.io/computerBear/making-accurate-sleep-function/
ENGINE_API void precise_sleep(f64 seconds);

// Initializes our buffer with query objects for usage each frame
void initialize(ComPtr<ID3D11Device> const& device);

// Frees the query objects
void shutdown();

// inserts a begin call for our disjoint query
void begin_frame(RenderContext& ctx);

// inserts a end call for our disjoint query
void end_frame(RenderContext& ctx);

// Waits and collects the disjoint data
bool collect_disjoint(ComPtr<ID3D11DeviceContext> const& ctx, D3D11_QUERY_DATA_TIMESTAMP_DISJOINT& disjoint);

// Indicates if we can already collect our disjoint data
bool can_collect();

// Retrieves the amount of frames tracked in our perf layer
s64 get_frame_count();

// Retrieves the current frame it's resource index.
//
// The resource index being the index into our N buffered arrays
s64 get_current_frame_resource_index();

// Retrieves the previous frame it's resource index.
//
// The resource index being the index into our N buffered arrays
s64 get_previous_frame_resource_index();

// Timer that exposes CPU and GPU functionality
class Timer final
{
public:
    Timer() = default;

    Timer(ComPtr<ID3D11Device> const& device)
    {
        D3D11_QUERY_DESC desc{};
        desc.Query = D3D11_QUERY_TIMESTAMP;
        desc.MiscFlags = 0;
        device->CreateQuery(&desc, m_begin.ReleaseAndGetAddressOf());
        device->CreateQuery(&desc, m_end.ReleaseAndGetAddressOf());
    }

    ~Timer() = default;

    void begin(RenderContext const& ctx);
    void end(RenderContext const& ctx);

    void flush(ComPtr<ID3D11DeviceContext> const& ctx, u64& begin, u64& end, f64& cpu_time);

private:
    ComPtr<ID3D11Query> m_begin;
    ComPtr<ID3D11Query> m_end;
    bool m_flushed = true;

    PrecisionTimer m_timer;
};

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

#define COMBINE1(X, Y) X##Y // helper macro
#define COMBINE(X, Y) COMBINE1(X, Y)
#define GPU_SCOPED_EVENT(ctx, name) \
    OPTICK_EVENT_DYNAMIC(name);     \
    Perf::ScopedGPUEvent COMBINE(perf_event, __LINE__) = Perf::ScopedGPUEvent((ctx), name)
#define GPU_MARKER(ctx, name) (ctx)->set_debug_marker(name);
#else
#define GPU_SCOPED_EVENT(ctx, name)
#define GPU_MARKER(ctx, name)
#endif

} // namespace Perf
