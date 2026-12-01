//-----------------------------------------------------------------
// Game Engine Object
// C++ Header - version v2_16 jan 2015
// Copyright DAE Programming Team
// http://www.digitalartsandentertainment.be/
//-----------------------------------------------------------------

#pragma once

class PrecisionTimer final
{
public:
    PrecisionTimer();
    ~PrecisionTimer();

    // Returns the elapsed time since Tick was called
    f64 get_delta_time(); // in seconds

    void reset();
    void start();
    void stop();

    // Returns the state
    bool is_stopped() const;

private:
    f64 m_seconds_per_tick = 0.0;

    u64 m_start_time = 0;
    u64 m_stop_time = 0;
    u64 m_delta_time = 0;

    bool m_is_stopped = false;
};

class Timer final
{
public:
    Timer();
    ~Timer();

    Timer(Timer const&) = delete;
    Timer& operator=(Timer const&) = delete;

    // Stores the start time
    void start(); // Call when unpaused.
    // Stores the current time
    void stop(); // Call when paused.

    // Returns the state
    bool is_stopped() const { return m_is_stopped; }

    f64 get_time() const
    {
        LARGE_INTEGER freq;
        ::QueryPerformanceFrequency(&freq);
        return static_cast<f64>(m_stop_time - m_base_time) / freq.QuadPart;
    }

    f64 get_time_in_ms() const
    {
        return get_time() * 1000.0;
    }

private:
    s64 m_base_time = 0;
    s64 m_stop_time = 0;

    bool m_is_stopped = true;
};
