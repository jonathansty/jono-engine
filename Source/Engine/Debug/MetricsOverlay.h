#pragma once
#include "Debug/OverlayManager.h"

template <int ValueCount>
class RunningAverage
{
public:
    void add_sample(f64 value)
    {
        m_values[m_idx] = value;
        m_idx = ++m_idx % ValueCount;

        m_last = value;
    }

    operator f64()
    {
        return average();
    }

    f64 average() const
    {
        f64 result = 0.0;
        for (auto i : m_values)
        {
            result += i;
        }

        result /= (f64)ValueCount;
        return result;
    }

    f64 last() const
    {
        return m_last;
    }

private:
    u32 m_idx = 0;
    f64 m_last = 0.0;
    std::array<f64, ValueCount> m_values{};
};

// Standard metrics overlay for showing:
// - FPS
// - Frametime
class MetricsOverlay : public DebugOverlay
{
public:
    MetricsOverlay(bool is_open = false);

    ~MetricsOverlay() override;

    MetricsOverlay(MetricsOverlay const&) = delete;
    MetricsOverlay& operator=(MetricsOverlay const&) = delete;

    void render_overlay() override;

    enum Timer
    {
        FrameTime,
        EventHandlingCPU,
        GameUpdateCPU,
        PresentCPU,
        RenderCPU,
        RenderGPU,
        Num
    };

    void update_timer(Timer timer, f64 time);
    f64 get_timer_ms(Timer timer) const { return m_times[timer].average(); }

private:
    static std::string const c_name;

    std::array<RunningAverage<30>, Timer::Num> m_times;
};
