#include "engine.pch.h"
#include "Perf.h"
#include "RenderContext.h"
#include "Logging.h"
#include <chrono>

#ifdef TRACY_ENABLE
#include <client/TracyProfiler.hpp>
#endif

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

// Tracy GPU zones per frame. Each zone writes two timestamps (begin + end) into its frame's zone pool. Zones past this
// limit are left out of Tracy (they still get their debug label).
constexpr u32 c_max_gpu_zones_per_frame = 256;
constexpr u32 c_zone_queries_per_frame = c_max_gpu_zones_per_frame * 2;

// Tracy's query ids are 16 bit and must be unique among the timestamps still in flight. Every frame slot owns its own
// id range: slot * c_zone_queries_per_frame + index in the slot's zone pool.
static_assert(c_zone_queries_per_frame * c_frames_in_flight <= 0x10000, "Tracy GPU query ids are 16 bit");

// CPU + GPU timing for one frame. The frame number picks the slot (frame % c_frames_in_flight).
struct FrameSlot
{
    PrecisionTimer cpu_timer;
    f64 cpu_ms = 0.0;
    s64 frame = 0;
    gfx::TimestampPoolHandle timestamp_pool;
    bool in_flight = false;
    bool has_begin = false;

    // Tracy GPU zones recorded in this frame
    gfx::TimestampPoolHandle zone_pool;
    u32 zone_query_count = 0;   // timestamps written into zone_pool this frame
    bool zones_active = false;  // a Tracy viewer was connected at begin_frame, so this frame records GPU zones
    u64 connection_id = 0;      // Tracy connection the zones were sent on; results for an older connection are dropped
};

static FrameSlot s_frames[c_frames_in_flight];

// Number of the frame being recorded (incremented in end_frame)
static s64 s_frame = 0;
static s64 s_dropped_frames = 0;
static f64 s_timestamp_period_ns = 0.0;
static bool s_gpu_timestamps_enabled = false;

#ifdef TRACY_ENABLE
static bool s_tracy_context_created = false;
static u8 s_tracy_context = 0;
// Read-back buffer for one frame's zone timestamps (graphics thread only)
static std::array<uint64_t, c_zone_queries_per_frame> s_zone_results{};
#endif

static FrameSlot& get_slot(s64 frame)
{
    return s_frames[frame % c_frames_in_flight];
}

#ifdef TRACY_ENABLE
static bool is_tracy_connected()
{
#ifdef TRACY_ON_DEMAND
    return tracy::GetProfiler().IsConnected();
#else
    return true;
#endif
}

static u64 get_tracy_connection_id()
{
#ifdef TRACY_ON_DEMAND
    return tracy::GetProfiler().ConnectionId();
#else
    return 0;
#endif
}

// Tracy query id of timestamp `index` in the zone pool of frame slot `slot_index`
static u16 to_tracy_query_id(u32 slot_index, u32 index)
{
    return static_cast<u16>(slot_index * c_zone_queries_per_frame + index);
}

// Tells Tracy the GPU time of one timestamp it was promised by a zone begin/end
static void send_tracy_gpu_time(u16 query_id, uint64_t gpu_time)
{
    auto* item = tracy::Profiler::QueueSerial();
    tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuTime);
    tracy::MemWrite(&item->gpuTime.gpuTime, static_cast<int64_t>(gpu_time));
    tracy::MemWrite(&item->gpuTime.queryId, query_id);
    tracy::MemWrite(&item->gpuTime.context, s_tracy_context);
    tracy::Profiler::QueueSerialFinish();
}

// Registers the GPU context with Tracy. Tracy places GPU times on its CPU timeline using one (CPU time, GPU time) pair
// taken at the same moment: write a timestamp, wait for the GPU, read it and take the CPU time right after.
// Same idea as TracyVkContext without VK_EXT_calibrated_timestamps (External/tracy/public/tracy/TracyVulkan.hpp).
// No later recalibration: over a very long capture the two clocks can drift apart a little.
static void create_tracy_gpu_context(gfx::RHI& rhi, gfx::TimestampPoolHandle const& pool)
{
    gfx::CommandBufferHandle cmd = rhi.acquire_command_buffer();
    cmd->reset_timestamps(pool, 0, 1);
    cmd->write_timestamp(pool, 0, gfx::PipelineStageBits::TopOfPipe);
    rhi.wait(rhi.submit(cmd));

    int64_t const cpu_time = tracy::Profiler::GetTime();
    uint64_t gpu_time = 0;
    if (!rhi.get_timestamp_results(pool, 0, 1, std::span<uint64_t>(&gpu_time, 1)))
    {
        LOG_WARNING(Graphics, "Tracy: calibration timestamp not available, GPU zones disabled");
        return;
    }

    s_tracy_context = static_cast<u8>(tracy::GetGpuCtxCounter().fetch_add(1, std::memory_order_relaxed));

    auto* item = tracy::Profiler::QueueSerial();
    tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuNewContext);
    tracy::MemWrite(&item->gpuNewContext.cpuTime, cpu_time);
    tracy::MemWrite(&item->gpuNewContext.gpuTime, static_cast<int64_t>(gpu_time));
    std::memset(&item->gpuNewContext.thread, 0, sizeof(item->gpuNewContext.thread));
    tracy::MemWrite(&item->gpuNewContext.period, static_cast<float>(s_timestamp_period_ns));
    tracy::MemWrite(&item->gpuNewContext.context, s_tracy_context);
    tracy::MemWrite(&item->gpuNewContext.flags, tracy::GpuContextFlags(0));
    tracy::MemWrite(&item->gpuNewContext.type, tracy::GpuContextType::Vulkan);
#ifdef TRACY_ON_DEMAND
    // Kept and replayed to every viewer that connects later
    tracy::GetProfiler().DeferItem(*item);
#endif
    tracy::Profiler::QueueSerialFinish();

    // Name shown on the GPU row. Tracy frees the copy.
    constexpr std::string_view c_name = "Graphics queue";
    auto* name = static_cast<char*>(tracy::tracy_malloc(c_name.size()));
    std::memcpy(name, c_name.data(), c_name.size());
    item = tracy::Profiler::QueueSerial();
    tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuContextName);
    tracy::MemWrite(&item->gpuContextNameFat.context, s_tracy_context);
    tracy::MemWrite(&item->gpuContextNameFat.ptr, reinterpret_cast<uint64_t>(name));
    tracy::MemWrite(&item->gpuContextNameFat.size, static_cast<uint16_t>(c_name.size()));
#ifdef TRACY_ON_DEMAND
    tracy::GetProfiler().DeferItem(*item);
#endif
    tracy::Profiler::QueueSerialFinish();

    s_tracy_context_created = true;
}

// Opens a Tracy GPU zone: writes the begin timestamp and tells Tracy which query id will hold it.
// Returns false (and writes nothing) when this frame records no zones or has no query space left.
static bool begin_tracy_zone(gfx::ICommandBuffer& cmd, std::string_view name, std::source_location const& location)
{
    u32 const slot_index = static_cast<u32>(s_frame % c_frames_in_flight);
    FrameSlot& slot = s_frames[slot_index];
    // Reserve the end timestamp too, so an opened zone can always be closed
    if (!slot.zones_active || slot.zone_query_count + 2 > c_zone_queries_per_frame)
    {
        return false;
    }

    u32 const index = slot.zone_query_count++;
    // Bottom of pipe, like TracyVulkan: written once all earlier commands have finished
    cmd.write_timestamp(slot.zone_pool, index, gfx::PipelineStageBits::BottomOfPipe);

    char const* file = location.file_name();
    char const* function = location.function_name();
    uint64_t const srcloc = tracy::Profiler::AllocSourceLocation(
        location.line(), file, std::strlen(file), function, std::strlen(function), name.data(), name.size());

    auto* item = tracy::Profiler::QueueSerial();
    tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuZoneBeginAllocSrcLocSerial);
    tracy::MemWrite(&item->gpuZoneBegin.cpuTime, tracy::Profiler::GetTime());
    tracy::MemWrite(&item->gpuZoneBegin.srcloc, srcloc);
    tracy::MemWrite(&item->gpuZoneBegin.thread, tracy::GetThreadHandle());
    tracy::MemWrite(&item->gpuZoneBegin.queryId, to_tracy_query_id(slot_index, index));
    tracy::MemWrite(&item->gpuZoneBegin.context, s_tracy_context);
    tracy::Profiler::QueueSerialFinish();
    return true;
}

// Closes the zone opened by begin_tracy_zone (zones nest, so Tracy pairs it with the innermost open one).
static void end_tracy_zone(gfx::ICommandBuffer& cmd)
{
    u32 const slot_index = static_cast<u32>(s_frame % c_frames_in_flight);
    FrameSlot& slot = s_frames[slot_index];

    u32 const index = slot.zone_query_count++;
    cmd.write_timestamp(slot.zone_pool, index, gfx::PipelineStageBits::BottomOfPipe);

    // The viewer reconnected since the zone began: the new connection never saw the begin
    if (get_tracy_connection_id() != slot.connection_id)
    {
        return;
    }

    auto* item = tracy::Profiler::QueueSerial();
    tracy::MemWrite(&item->hdr.type, tracy::QueueType::GpuZoneEndSerial);
    tracy::MemWrite(&item->gpuZoneEnd.cpuTime, tracy::Profiler::GetTime());
    tracy::MemWrite(&item->gpuZoneEnd.thread, tracy::GetThreadHandle());
    tracy::MemWrite(&item->gpuZoneEnd.queryId, to_tracy_query_id(slot_index, index));
    tracy::MemWrite(&item->gpuZoneEnd.context, s_tracy_context);
    tracy::Profiler::QueueSerialFinish();
}

// Reads back the zone timestamps of a finished frame and sends them to Tracy.
// Returns false when the GPU has not written them all yet (try again later).
static bool collect_tracy_zones(gfx::RHI& rhi, u32 slot_index)
{
    FrameSlot& slot = s_frames[slot_index];
    if (slot.zone_query_count == 0)
    {
        return true;
    }

    std::span<uint64_t> const results(s_zone_results.data(), slot.zone_query_count);
    if (!rhi.get_timestamp_results(slot.zone_pool, 0, slot.zone_query_count, results))
    {
        return false;
    }

    for (uint32_t i = 0; i < slot.zone_query_count; ++i)
    {
        send_tracy_gpu_time(to_tracy_query_id(slot_index, i), results[i]);
    }
    slot.zone_query_count = 0;
    return true;
}
#endif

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

#ifdef TRACY_ENABLE
        s_frames[i].zone_pool = rhi->create_timestamp_pool(c_zone_queries_per_frame);
        s_frames[i].zone_query_count = 0;
        s_frames[i].zones_active = false;
        if (!s_frames[i].zone_pool)
        {
            all_created = false;
        }
#endif
    }

    if (!all_created)
    {
        shutdown();
        return;
    }

    s_gpu_timestamps_enabled = true;

#ifdef TRACY_ENABLE
    // Only once per run: Tracy has no way to remove a GPU context again
    if (!s_tracy_context_created)
    {
        create_tracy_gpu_context(*rhi, s_frames[0].zone_pool);
    }
#endif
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
        s_frames[i].zone_pool.reset();
        s_frames[i].zone_query_count = 0;
        s_frames[i].zones_active = false;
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

    // Zones of a dropped frame are never collected; Tracy shows them without an end time.
    slot.zone_query_count = 0;
    slot.zones_active = false;
#ifdef TRACY_ENABLE
    // Decided once per frame, so a viewer connecting mid-frame never sees half a frame's zones
    if (slot.has_begin && s_tracy_context_created && slot.zone_pool && is_tracy_connected())
    {
        ctx.cmd.reset_timestamps(slot.zone_pool, 0, c_zone_queries_per_frame);
        slot.zones_active = true;
        slot.connection_id = get_tracy_connection_id();
    }
#endif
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

#ifdef TRACY_ENABLE
        // Same submit as the frame timestamps; keep the slot in flight until both can be read
        if (!collect_tracy_zones(*rhi, i))
        {
            continue;
        }
#endif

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

ScopedGPUEvent::ScopedGPUEvent(Graphics::RenderContext* ctx, std::string_view name, std::source_location location)
  : m_name(name)
  , m_ctx(ctx)
{
    if (m_ctx)
    {
        m_ctx->cmd.push_debug_label(m_name);
#ifdef TRACY_ENABLE
        m_tracy_zone = begin_tracy_zone(m_ctx->cmd, m_name, location);
#else
        UNREFERENCED_PARAMETER(location);
#endif
    }
}

ScopedGPUEvent::~ScopedGPUEvent()
{
    if (m_ctx)
    {
#ifdef TRACY_ENABLE
        if (m_tracy_zone)
        {
            end_tracy_zone(m_ctx->cmd);
        }
#endif
        m_ctx->cmd.pop_debug_label();
    }
}

} // namespace Perf
