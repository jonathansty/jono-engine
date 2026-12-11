#pragma once

#include <cstdio>
#include <iostream>
#include <print>
#include <string>
#include <string_view>
#include <format>
#include <utility>

namespace gfx::core
{

enum class LogLevel    { Verbose, Info, Warning, Error };
enum class LogCategory { Core, Test, General, Engine, Renderer, RHI, Textures };

namespace
{
#ifdef _WIN32
    void set_console_color(LogLevel level)
    {
        HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
        switch (level)
        {
            case LogLevel::Verbose:
            case LogLevel::Info:
                SetConsoleTextAttribute(hConsole, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
                break;
            case LogLevel::Warning:
                SetConsoleTextAttribute(hConsole, FOREGROUND_RED | FOREGROUND_GREEN);
                break;
            case LogLevel::Error:
                SetConsoleTextAttribute(hConsole, FOREGROUND_RED);
                break;
        }
    }
#else
    void set_console_color(LogLevel level)
    {
        std::cout << "\033[0m"; // Reset color
        switch (level)
        {
            case LogLevel::Verbose:
            case LogLevel::Info:
                // Default color
                break;
            case LogLevel::Warning:
                std::cout << "\033[33m"; // Yellow
                break;
            case LogLevel::Error:
                std::cout << "\033[31m"; // Red
                break;
        }
    }
#endif

}

// Claude generated logging library with manual additions.
namespace Log
{
    namespace detail
    {
        constexpr std::string_view to_string(LogLevel level)
        {
            switch (level)
            {
                case LogLevel::Verbose: return "VERBOSE";
                case LogLevel::Info:    return "INFO";
                case LogLevel::Warning: return "WARNING";
                case LogLevel::Error:   return "ERROR";
            }
            std::unreachable();
        }

        constexpr std::string_view to_string(LogCategory category)
        {
            switch (category)
            {
                case LogCategory::Core:     return "Core";
                case LogCategory::RHI:     return "RHI";
                case LogCategory::Test:     return "Test";
                case LogCategory::General:  return "General";
                case LogCategory::Engine:   return "Engine";
                case LogCategory::Renderer: return "Renderer";
                case LogCategory::Textures: return "Textures";
            }
            std::unreachable();
        }

        template<typename... Args>
        void write(LogLevel level, LogCategory category, std::format_string<Args...> fmt, Args&&... args)
        {
            set_console_color(level);

            std::string result = std::format("[{}][{}] - {}", to_string(level), to_string(category),
                std::format(fmt, std::forward<Args>(args)...));

            std::println("{}", result);

            // stdout is buffered when piped, flush errors so they survive a crash.
            if (level == LogLevel::Error)
            {
                std::fflush(stdout);
            }
            #if _WINDOWS
            ::OutputDebugStringA((result + "\n").c_str());
            #endif


        }
    }

    template<typename... Args>
    void verbose(LogCategory category, std::format_string<Args...> fmt, Args&&... args)
    {
        detail::write(LogLevel::Verbose, category, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    void info(LogCategory category, std::format_string<Args...> fmt, Args&&... args)
    {
        detail::write(LogLevel::Info, category, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    void warning(LogCategory category, std::format_string<Args...> fmt, Args&&... args)
    {
        detail::write(LogLevel::Warning, category, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    void error(LogCategory category, std::format_string<Args...> fmt, Args&&... args)
    {
        detail::write(LogLevel::Error, category, fmt, std::forward<Args>(args)...);
    }
}

} // namespace gfx::core

// Convenience: code inside namespace gfx can use Log / LogCategory unqualified.
namespace gfx
{
namespace Log = core::Log;
using core::LogCategory;
using core::LogLevel;
}
