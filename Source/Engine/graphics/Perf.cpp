#include "engine.pch.h"
#include "Perf.h"
#include "RenderContext.h"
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

// CPU + GPU timing for one frame. The frame number picks the slot (frame % c_frames_in_flight).
struct FrameSlot
{
    PrecisionTimer cpu_timer;
    f64 cpu_ms = 0.0;
    s64 frame = 0;
    gfx::TimestampPoolHandle timestamp_pool;
    bool in_flight = false;
    bool has_begin = false;
};

static FrameSlot s_frames[c_frames_in_flight];

// Number of the frame being recorded (incremented in end_frame)
static s64 s_frame = 0;
static s64 s_dropped_frames = 0;
static f64 s_timestamp_period_ns = 0.0;
static bool s_gpu_timestamps_enabled = false;

static FrameSlot& get_slot(s64 frame)
{
    return s_frames[frame % c_frames_in_flight];
}

void initialize()
{
    s_dropped_frames = 0;
    s_gpu_timestamps_enabled = false;
    s_timestamp_period_ns = 0.0;

    gfx::RHI* rhi = gfx::RHI::get();
    if (!rhi)
    {
        return;
    }

    s_timestamp_period_ns = static_cast<f64>(rhi->get_timestamp_period_ns());
    if (s_timestamp_period_ns <= 0.0)
    {
        return;
    }

    bool all_created = true;
    for (u32 i = 0; i < c_frames_in_flight; ++i)
    {
        s_frames[i].timestamp_pool = rhi->create_timestamp_pool(2);
        s_frames[i].in_flight = false;
        s_frames[i].has_begin = false;
        if (!s_frames[i].timestamp_pool)
        {
            all_created = false;
        }
    }

    if (!all_created)
    {
        shutdown();
        return;
    }

    s_gpu_timestamps_enabled = true;
}

void shutdown()
{
    s_gpu_timestamps_enabled = false;
    if (gfx::RHI* rhi = gfx::RHI::get())
    {
        rhi->wait_idle();
    }
    for (u32 i = 0; i < c_frames_in_flight; ++i)
    {
        s_frames[i].timestamp_pool.reset();
        s_frames[i].in_flight = false;
        s_frames[i].has_begin = false;
    }
}

void begin_frame(Graphics::RenderContext& ctx)
{
    FrameSlot& slot = get_slot(s_frame);
    if (slot.in_flight)
    {
        ++s_dropped_frames;
        slot.in_flight = false;
    }

    slot.frame = s_frame;
    slot.has_begin = false;
    slot.cpu_timer.reset();
    slot.cpu_timer.start();

    if (s_gpu_timestamps_enabled && slot.timestamp_pool)
    {
        ctx.cmd.reset_timestamps(slot.timestamp_pool, 0, 2);
        ctx.cmd.write_timestamp(slot.timestamp_pool, 0, gfx::PipelineStageBits::TopOfPipe);
        slot.has_begin = true;
    }
}

void end_frame(Graphics::RenderContext& ctx)
{
    FrameSlot& slot = get_slot(s_frame);
    if (s_gpu_timestamps_enabled && slot.has_begin && slot.timestamp_pool)
    {
        ctx.cmd.write_timestamp(slot.timestamp_pool, 1, gfx::PipelineStageBits::BottomOfPipe);
        slot.in_flight = true;
    }
    slot.has_begin = false;

    slot.cpu_timer.stop();
    slot.cpu_ms = slot.cpu_timer.get_delta_time() * 1000.0;

    ++s_frame;
}

bool collect_frame_timing(FrameTiming& timing)
{
    if (!s_gpu_timestamps_enabled)
    {
        return false;
    }

    gfx::RHI* rhi = gfx::RHI::get();
    if (!rhi)
    {
        return false;
    }

    bool found = false;
    for (u32 i = 0; i < c_frames_in_flight; ++i)
    {
        FrameSlot& slot = s_frames[i];
        if (!slot.in_flight || !slot.timestamp_pool)
        {
            continue;
        }

        uint64_t results[2]{};
        if (rhi->get_timestamp_results(slot.timestamp_pool, 0, 2, results))
        {
            uint64_t const delta = (results[1] >= results[0]) ? (results[1] - results[0]) : 0;
            f64 const gpu_ms = (static_cast<f64>(delta) * s_timestamp_period_ns) * 1e-6;
            slot.in_flight = false;

            if (!found || slot.frame > timing.frame)
            {
                timing.frame = slot.frame;
                timing.gpu_ms = gpu_ms;
                timing.cpu_ms = slot.cpu_ms;
                found = true;
            }
        }
    }

    return found;
}

s64 get_frame_count()
{
    return s_frame;
}

s64 get_dropped_frame_count()
{
    return s_dropped_frames;
}

ScopedGPUEvent::ScopedGPUEvent(Graphics::RenderContext* ctx, std::string_view name)
  : m_name(name)
  , m_ctx(ctx)
{
    if (m_ctx)
    {
        m_ctx->cmd.push_debug_label(m_name);
    }
}

ScopedGPUEvent::~ScopedGPUEvent()
{
    if (m_ctx)
    {
        m_ctx->cmd.pop_debug_label();
    }
}

} // namespace Perf
