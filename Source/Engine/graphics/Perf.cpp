#include "engine.pch.h"
#include "Perf.h"
#include <chrono>

namespace Perf
{

void precise_sleep(f64 seconds)
{
    static f64 s_estimate = 5e-3;
    static f64 s_mean = 5e-3;
    static f64 s_m2 = 0.0;
    static s64 s_count = 1;

    while (seconds > s_estimate)
    {
        auto start = std::chrono::high_resolution_clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        auto end = std::chrono::high_resolution_clock::now();

        f64 observed = (end - start).count() / 1e9;
        seconds -= observed;

        ++s_count;
        f64 delta = observed - s_mean;
        s_mean += delta / s_count;
        s_m2 += delta * (observed - s_mean);
        f64 stddev = std::sqrt(s_m2 / (s_count - 1));
        s_estimate = s_mean + stddev;
    }

    // spin lock
    auto start = std::chrono::high_resolution_clock::now();
    while ((std::chrono::high_resolution_clock::now() - start).count() / 1e9 < seconds)
        ;
}

constexpr u32 c_frames = 2;
static_assert(c_frames >= 2, "Number of buffered frames need to be atleast 2 to implement a double buffering strategy.");

// Query stack to keep track of our disjoint queries
static ComPtr<ID3D11Query> s_disjoint_query[c_frames];

// Global state to track performance related states
static s64 s_frame = 0;
static s64 s_previous[c_frames] = {};

// Tracy GPU context. Created and used on the graphics thread (it issues queries on the immediate context).
static TracyD3D11Ctx s_gpu_profiler_context = nullptr;

void Timer::begin(RenderContext const& ctx)
{
    // When the timer is not flushed this means we haven't retrieved the data. This is not valid behaviour.
    assert(m_flushed);
    m_flushed = false;

    m_timer.reset();
    m_timer.start();

    ctx.m_context->End(m_begin.Get());
}

void Timer::end(RenderContext const& ctx)
{
    m_timer.stop();

    ctx.m_context->End(m_end.Get());
}

void Timer::flush(ComPtr<ID3D11DeviceContext> const& ctx, u64& start, u64& end, f64& cpu_time)
{
    m_flushed = true;
    ctx->GetData(m_begin.Get(), &start, sizeof(u64), 0);
    ctx->GetData(m_end.Get(), &end, sizeof(u64), 0);

    cpu_time = m_timer.get_delta_time();
}

void initialize(ComPtr<ID3D11Device> const& device)
{
    D3D11_QUERY_DESC desc{};
    desc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
    desc.MiscFlags = 0;
    for (u32 i = 0; i < c_frames; ++i)
    {
        device->CreateQuery(&desc, s_disjoint_query[i].ReleaseAndGetAddressOf());
    }
}

void shutdown()
{
    for (u32 i = 0; i < c_frames; ++i)
    {
        s_disjoint_query[i].Reset();
    }

#ifdef TRACY_ENABLE
    // The graphics thread has been joined, so nothing else touches the immediate context while Tracy drains its queries
    if (s_gpu_profiler_context)
    {
        TracyD3D11Destroy(s_gpu_profiler_context);
        s_gpu_profiler_context = nullptr;
    }
#endif
}

TracyD3D11Ctx get_gpu_profiler_context()
{
    return s_gpu_profiler_context;
}

void begin_frame(RenderContext& ctx)
{
#ifdef TRACY_ENABLE
    if (!s_gpu_profiler_context)
    {
        ComPtr<ID3D11Device> device;
        ctx.m_context->GetDevice(device.GetAddressOf());
        s_gpu_profiler_context = TracyD3D11Context(device.Get(), ctx.m_context);

        constexpr char c_name[] = "D3D11 Immediate";
        TracyD3D11ContextName(s_gpu_profiler_context, c_name, static_cast<u16>(sizeof(c_name) - 1));
    }
#endif

    // #TODO: Remove raw D3D11 usage for queries
    ctx.m_context->Begin(s_disjoint_query[get_current_frame_resource_index()].Get());
}

void end_frame(RenderContext& ctx)
{
    // #TODO: Remove raw D3D11 usage for queries
    ctx.m_context->End(s_disjoint_query[get_current_frame_resource_index()].Get());

    // Update our frame state
    for (u32 i = 0; i < c_frames - 1; ++i)
    {
        u32 curr = c_frames - 1 - i;
        u32 prev = c_frames - 2 - i;
        s_previous[curr] = s_previous[prev];
    }
    s_previous[0] = (s_previous[0] + 1) % c_frames;

    ++s_frame;

#ifdef TRACY_ENABLE
    if (s_gpu_profiler_context)
    {
        TracyD3D11Collect(s_gpu_profiler_context);
    }
#endif
}

bool collect_disjoint(ComPtr<ID3D11DeviceContext> const& ctx, D3D11_QUERY_DATA_TIMESTAMP_DISJOINT& disjoint)
{
    // TODO: Figure out how to really make this double buffered. In D3D11 our previous frame timers aren't even really done after executing 1 frame
    s64 previous = get_previous_frame_resource_index();
    while (S_OK != ctx->GetData(s_disjoint_query[previous].Get(), &disjoint, sizeof(D3D11_QUERY_DATA_TIMESTAMP_DISJOINT), 0))
    {
        Perf::precise_sleep(0.001);
    }
    return !disjoint.Disjoint;
}

bool can_collect()
{
    return s_frame > (static_cast<s64>(c_frames) - 2);
}

s64 get_frame_count()
{
    return s_frame;
}

s64 get_current_frame_resource_index()
{
    return s_previous[0];
}

s64 get_previous_frame_resource_index()
{
    return s_previous[c_frames - 1];
}

ScopedGPUEvent::ScopedGPUEvent(RenderContext* ctx, std::string_view name)
  : m_name(name)
  , m_ctx(ctx)
{
    m_ctx->begin_debug_event(name.data());
}

ScopedGPUEvent::~ScopedGPUEvent()
{
    if (m_ctx)
    {
        m_ctx->end_debug_event();
    }
}

} // namespace Perf
