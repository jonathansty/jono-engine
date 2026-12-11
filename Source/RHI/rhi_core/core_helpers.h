#pragma once

#include <algorithm>
#include <chrono>
#include <random>

namespace gfx::core
{

// Measures wall-clock time from construction (or the last reset) on the CPU.
class Stopwatch
{
public:
    void reset() { m_start = std::chrono::steady_clock::now(); }

    double elapsed_ms() const
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
    }

private:
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
};

class RandomHelpers
{
public:

    template <typename T>
    static T range(T min, T max)
    {
        if (max < min)
        {
            std::swap(min, max);
        }
        auto dist = std::uniform_real_distribution<T>(min, max);
        return dist(m_mt19937);
    }

    template <typename T>
    static int range(int min, int max)
    {
        auto dist = std::uniform_int_distribution<int>(min, max);
        return dist(m_mt19937);
    }

    static void reseed()
    {
        m_mt19937 = std::mt19937(static_cast<unsigned int>(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    }

private:
    inline static std::mt19937 m_mt19937;
};

} // namespace gfx::core

namespace gfx
{
using core::Stopwatch;
using core::RandomHelpers;
}
