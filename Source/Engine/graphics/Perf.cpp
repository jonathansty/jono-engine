#include "engine.pch.h"
#include "Perf.h"
#include <algorithm>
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

// Queries and CPU timings for one frame. The frame number picks the slot (frame % c_frames_in_flight), so a slot is
// reused c_frames_in_flight frames after it was written.
struct FrameQueries
{
    ComPtr<ID3D11Query> disjoint;
    ComPtr<ID3D11Query> begin;
    ComPtr<ID3D11Query> end;

    PrecisionTimer cpu_timer;
    f64 cpu_ms = 0.0;

    s64 frame = 0;
    bool pending = false; // Submitted to the GPU and not read back yet
};

static FrameQueries s_frames[c_frames_in_flight];

// Number of the frame being recorded (incremented in end_frame)
static s64 s_frame = 0;
static s64 s_dropped = 0;

// Tracy GPU context. Created and used on the graphics thread (it issues queries on the immediate context).
static TracyD3D11Ctx s_gpu_profiler_context = nullptr;

static FrameQueries& get_slot(s64 frame)
{
    return s_frames[frame % c_frames_in_flight];
}

void initialize(ComPtr<ID3D11Device> const& device)
{
    D3D11_QUERY_DESC disjoint_desc{};
    disjoint_desc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;

    D3D11_QUERY_DESC timestamp_desc{};
    timestamp_desc.Query = D3D11_QUERY_TIMESTAMP;

    for (FrameQueries& slot : s_frames)
    {
        device->CreateQuery(&disjoint_desc, slot.disjoint.ReleaseAndGetAddressOf());
        device->CreateQuery(&timestamp_desc, slot.begin.ReleaseAndGetAddressOf());
        device->CreateQuery(&timestamp_desc, slot.end.ReleaseAndGetAddressOf());
        slot.pending = false;
    }
}

void shutdown()
{
    for (FrameQueries& slot : s_frames)
    {
        slot.disjoint.Reset();
        slot.begin.Reset();
        slot.end.Reset();
        slot.pending = false;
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

    FrameQueries& slot = get_slot(s_frame);

    // The GPU is more than c_frames_in_flight frames behind: give up on that frame instead of waiting for it.
    // Begin/End on a query whose data was never read is valid in D3D11, the old result is simply discarded.
    if (slot.pending)
    {
        slot.pending = false;
        ++s_dropped;
    }

    slot.frame = s_frame;
    slot.cpu_timer.reset();
    slot.cpu_timer.start();

    // #TODO: Remove raw D3D11 usage for queries
    ctx.m_context->Begin(slot.disjoint.Get());
    ctx.m_context->End(slot.begin.Get());
}

void end_frame(RenderContext& ctx)
{
    FrameQueries& slot = get_slot(s_frame);

    // #TODO: Remove raw D3D11 usage for queries
    ctx.m_context->End(slot.end.Get());
    ctx.m_context->End(slot.disjoint.Get());

    slot.cpu_timer.stop();
    slot.cpu_ms = slot.cpu_timer.get_delta_time() * 1000.0;
    slot.pending = true;

    ++s_frame;

#ifdef TRACY_ENABLE
    // Non-blocking: Tracy polls its own disjoint query with D3D11_ASYNC_GETDATA_DONOTFLUSH and returns if it is not ready
    if (s_gpu_profiler_context)
    {
        TracyD3D11Collect(s_gpu_profiler_context);
    }
#endif
}

bool collect_frame_timing(ID3D11DeviceContext* ctx, FrameTiming& timing)
{
    bool found = false;

    // Oldest submitted frame first. The GPU finishes frames in order, so the first one that is not ready ends the loop.
    s64 const first = std::max<s64>(0, s_frame - static_cast<s64>(c_frames_in_flight));
    for (s64 frame = first; frame < s_frame; ++frame)
    {
        FrameQueries& slot = get_slot(frame);
        if (!slot.pending || slot.frame != frame)
        {
            continue;
        }

        // DONOTFLUSH: never force a command buffer flush just to poll. Present already flushed these frames.
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
        if (ctx->GetData(slot.disjoint.Get(), &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
        {
            break;
        }

        // The timestamps were issued before the disjoint query ended, so they are done too.
        u64 begin = 0;
        u64 end = 0;
        if (ctx->GetData(slot.begin.Get(), &begin, sizeof(begin), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
            ctx->GetData(slot.end.Get(), &end, sizeof(end), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
        {
            break;
        }

        slot.pending = false;

        // Disjoint means the GPU clock changed (e.g. power state) during the frame, so the timestamps can't be compared
        if (disjoint.Disjoint || disjoint.Frequency == 0 || end < begin)
        {
            continue;
        }

        timing.frame = frame;
        timing.gpu_ms = static_cast<f64>(end - begin) / static_cast<f64>(disjoint.Frequency) * 1000.0;
        timing.cpu_ms = slot.cpu_ms;
        found = true;
    }

    return found;
}

s64 get_frame_count()
{
    return s_frame;
}

s64 get_dropped_frame_count()
{
    return s_dropped;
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
