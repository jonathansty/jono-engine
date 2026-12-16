#pragma once

#include "RingBuffer.h"
#include "singleton.h"
#include <fmt/printf.h>
#include <fstream>

#include "PlatformIO.h"

// Severity levels used for logging
enum class LogSeverity
{
    Verbose,
    Info,
    Warning,
    Error,
    Fatal
};

enum class LogCategory
{
    Unknown,
    Graphics,
    IO,
    System,
    Game,
    UI,
    Input
};

namespace Logging
{

CORE_API inline char const* to_string(LogCategory category)
{
    switch (category)
    {
        case LogCategory::Graphics:
            return "Graphics";
        case LogCategory::IO:
            return "IO";
        case LogCategory::System:
            return "System";
        case LogCategory::Game:
            return "Game";
        case LogCategory::UI:
            return "UI";
        case LogCategory::Input:
            return "Input";
        case LogCategory::Unknown:
        default:
            return "Unknown";
    }
}

CORE_API inline char const* to_string(LogSeverity severity)
{
    switch (severity)
    {
        case LogSeverity::Verbose:
            return "Verbose";
        case LogSeverity::Info:
            return "Info";
        case LogSeverity::Warning:
            return "Warning";
        case LogSeverity::Error:
            return "Error";
        case LogSeverity::Fatal:
            return "Fatal";
    }
    return "";
}

} // namespace Logging

// Entry used to store log information
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4251)
#endif
struct CORE_API LogEntry
{
    LogSeverity m_severity = LogSeverity::Info;
    LogCategory m_category = LogCategory::Unknown;
    char const* m_file = nullptr;
    int m_line = 0;

    std::string to_message() const
    {
        return fmt::sprintf("[%s(%d)][%s][%s] %s", m_file, m_line, Logging::to_string(m_category), Logging::to_string(m_severity), get_message().c_str());
    }

    std::string const& get_message() const { return m_message; }

    std::thread::id get_thread_id() const { return m_thread_id; }

    std::thread::id m_thread_id{};
    std::string m_message;
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif

inline SYSTEMTIME get_system_time()
{
    SYSTEMTIME time{};
    ::GetSystemTime(&time);
    return time;
}

inline std::string get_timestamp(SYSTEMTIME const& time)
{
    return fmt::format("{}{}{}{}{}{}", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
}

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4251)
#endif

// Log manager that allows storing log entries in memory
class CORE_API Logger final : public TSingleton<Logger>
{
public:
    Logger();
    ~Logger() override;

    static constexpr int c_buffer_size = 512;

    using Severity = LogSeverity;

    void init();
    void deinit();
    void log(LogEntry const& entry);

    void clear() { m_buffer.clear(); }
    RingBuffer<LogEntry, c_buffer_size> const& get_buffer() const { return m_buffer; }

    // Hack to scroll down to bottom if new data was received
    bool m_has_new_messages = false;

private:
    void thread_flush();

    std::atomic<bool> m_running = false;
    bool m_initialized = false;

    // Time we started the game and logging data
    SYSTEMTIME m_time{};

    std::mutex m_lock;
    std::condition_variable m_cv;
    RingBuffer<LogEntry, c_buffer_size> m_buffer;

    std::vector<std::string> m_to_flush;
    std::thread m_worker;

    IO::IFileRef m_file;
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// Namespace that contains helper functions related to logging
namespace Logging
{
template <typename S, typename... Args>
void log(char const* file, int line, LogCategory category, LogSeverity severity, S const& format, Args&&... args)
{
    // For now return manually here. This should be driven by some configuration
    // if (severity == LogSeverity::Verbose)
    //	return;

    std::thread::id current_id = std::this_thread::get_id();

    std::string msg = fmt::vformat(format, fmt::make_format_args(args...));
    LogEntry entry = LogEntry();
    entry.m_severity = severity;
    entry.m_thread_id = current_id;
    entry.m_message = msg;
    entry.m_file = file;
    entry.m_line = line;
    entry.m_category = category;
    Logger::instance()->log(entry);
}

} // namespace Logging

// Expose some logging macros
#define LOG(category, severity, message, ...) Logging::log(__FILE__, __LINE__, category, severity, message, __VA_ARGS__)

#define LOG_FATAL(category, message, ...)                                 \
    LOG(LogCategory::category, LogSeverity::Fatal, message, __VA_ARGS__); \
    assert("Fatal error occurred! See log for more details.")

#define LOG_ERROR(category, message, ...) LOG(LogCategory::category, LogSeverity::Error, message, __VA_ARGS__)
#define LOG_INFO(category, message, ...) LOG(LogCategory::category, LogSeverity::Info, message, __VA_ARGS__)
#define LOG_VERBOSE(category, message, ...) LOG(LogCategory::category, LogSeverity::Verbose, message, __VA_ARGS__)
#define LOG_WARNING(category, message, ...) LOG(LogCategory::category, LogSeverity::Warning, message, __VA_ARGS__)
