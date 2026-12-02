#include "engine.pch.h"
#include "GameEngine.h"
#include "MetricsOverlay.h"
#include "Memory.h"

#include <inttypes.h>

MetricsOverlay::MetricsOverlay(bool is_open)
  : DebugOverlay(is_open, "MetricsOverlay")
  , m_times({})
{
}

MetricsOverlay::~MetricsOverlay()
{
}

void MetricsOverlay::render_overlay()
{
    auto engine = GameEngine::instance();
    if (m_is_open)
    {
        ImGuiID property_dock_id = get_global_context()->m_engine->get_property_dock_id();
        if (property_dock_id)
        {
            ImGui::SetNextWindowDockID(property_dock_id, ImGuiCond_Once);
        }

        ImGui::Begin(c_name.c_str(), &m_is_open);

        // Snapshot: the graphics thread keeps adding samples while the UI is built
        Timers const times = get_timers();

        bool enable_vsync = GameEngine::instance()->get_vsync_enabled();
        if (ImGui::Checkbox("Enable VSync", &enable_vsync))
        {
            engine->set_vsync_enabled(enable_vsync);
        }

        bool enable_limiter = (GameEngine::instance()->m_engine_cfg.max_frametime > 0.0f);
        s32 target = enable_limiter ? s32(1.0 / engine->m_engine_cfg.max_frametime) : 0;
        if (ImGui::Checkbox("Enable Frame Limiter", &enable_limiter))
        {
            engine->m_engine_cfg.max_frametime = times[Timer::FrameTime].average() * 0.001;
            if (!enable_limiter)
            {
                engine->m_engine_cfg.max_frametime = 0.0f;
            }
        }

        ImGui::SameLine();
        if (ImGui::InputInt("Target FPS", &target, 1, 5, ImGuiInputTextFlags_EnterReturnsTrue) && enable_limiter)
        {
            target = std::max(30, target);
            engine->m_engine_cfg.max_frametime = 1.0 / (f64)target;
        }

        f64 fps = 1.0 / (times[Timer::FrameTime].average() * 0.001);
        ImGui::Text("FPS: %d", int(fps));

        if (ImGui::CollapsingHeader("Memory", ImGuiTreeNodeFlags_DefaultOpen))
        {
            MemoryTracker* tracker = get_memory_tracker();
            ImGui::Text("Usage: %.4f (MB)", (double)tracker->m_total_memory_usage / 1'000'000.0);
            ImGui::Text("Allocations: %" PRIi64, (s64)tracker->m_current_allocs);

            std::vector<std::pair<MemoryCategory, size_t>> data{};
            for (u32 i = 0; i < *MemoryCategory::Count; ++i)
            {
                data.push_back({ (MemoryCategory)i, tracker->m_total_per_category[i] });
            }
            std::sort(data.begin(), data.end(), [](auto const& lhs, auto const& rhs)
                { return lhs.second > rhs.second; });
            for (auto const& d : data)
            {
                ImGui::Text("\t%s (KB): %.4f", memory_category_to_string(d.first), (double)d.second / 1'000);
            }
        }

        if (ImGui::CollapsingHeader("Timers", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Text("FrameTime:  %.4f ms", times[Timer::FrameTime].last());
            ImGui::Text("GameUpdate: %.4f ms", times[Timer::GameUpdateCPU].last());
            ImGui::Text("EventProcessing:  %.4f ms", times[Timer::EventHandlingCPU].last());
            ImGui::Text("RenderCPU:  %.4f ms", times[Timer::RenderCPU].last());
            ImGui::Text("RenderGPU:  %.4f ms", times[Timer::RenderGPU].last());
            ImGui::Text("PresentCPU:  %.4f ms", times[Timer::PresentCPU].last());
        }

        ImGui::End();
    }
}

void MetricsOverlay::update_timer(Timer timer, f64 time)
{
    assert(timer >= 0 && timer < Timer::Num);
    std::lock_guard lock{ m_times_cs };
    m_times[timer].add_sample(time);
}

f64 MetricsOverlay::get_timer_ms(Timer timer) const
{
    std::lock_guard lock{ m_times_cs };
    return m_times[timer].average();
}

MetricsOverlay::Timers MetricsOverlay::get_timers() const
{
    std::lock_guard lock{ m_times_cs };
    return m_times;
}

std::string const MetricsOverlay::c_name = "Metrics";
