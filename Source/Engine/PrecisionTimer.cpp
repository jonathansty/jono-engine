#include "engine.pch.h"
#include "PrecisionTimer.h"

//=======================================================================================
// PrecisionTimer.cpp by Frank Luna (C) 2008 All Rights Reserved.
// Adapted for DAE GP1 by Bart Uyttenhove
//=======================================================================================
PrecisionTimer::PrecisionTimer()
{
    s64 counts_per_sec = 0;
    QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&counts_per_sec));
    m_seconds_per_tick = 1.0 / static_cast<f64>(counts_per_sec);

    reset();
}

PrecisionTimer::~PrecisionTimer() = default;

f64 PrecisionTimer::get_delta_time()
{
    if (!m_is_stopped)
    {
        QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&m_stop_time));
        m_delta_time = m_stop_time - m_start_time;
    }
    return static_cast<f64>(m_delta_time) * m_seconds_per_tick;
}

void PrecisionTimer::reset()
{
    u64 curr_time = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&curr_time));

    m_stop_time = curr_time;
    m_start_time = curr_time;
    m_is_stopped = false;
}

void PrecisionTimer::start()
{
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&m_start_time));
    m_stop_time = m_start_time;
    m_is_stopped = false;
}

void PrecisionTimer::stop()
{
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&m_stop_time));

    m_delta_time = m_stop_time - m_start_time;

    m_is_stopped = true;
}

bool PrecisionTimer::is_stopped() const
{
    return m_is_stopped;
}

void Timer::start()
{
    assert(m_is_stopped);
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&m_base_time));
    m_is_stopped = false;
}

void Timer::stop()
{
    assert(!m_is_stopped);
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&m_stop_time));
    m_is_stopped = true;
}

Timer::Timer() = default;

Timer::~Timer() = default;
