#pragma once

#ifdef WIN64
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif // _WIN64

// Feature Defines used to control compile time behaviour
// #define FEATURE_D2D    true    // Flag to control if D2D can be used or not
// #define FEATURE_XAUDIO true    // Flag to control if XAudio can be used or not

#include <stdint.h>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <array>
#include <thread>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include <set>

#include "Identifier.h"

// Define M_PI and other constants
#define _USE_MATH_DEFINES
#include <math.h>

#include <fmt/core.h>
#include <fmt/format.h>

#include <cassert>

// Profiling (Tracy). How to capture: Documentation/Profiling.md
// TRACY_ENABLE comes from the build (dependencies.lua). Without it every macro below compiles to nothing.
#include <tracy/Tracy.hpp>

#define JONO_CONCAT_IMPL(a, b) a##b
#define JONO_CONCAT(a, b) JONO_CONCAT_IMPL(a, b)

namespace Profiling::Detail
{
// Lets JONO_EVENT() take an optional name: a null zone name makes Tracy show the enclosing function instead.
constexpr char const* zone_name()
{
    return nullptr;
}
constexpr char const* zone_name(char const* name)
{
    return name;
}
} // namespace Profiling::Detail

#ifdef TRACY_ENABLE
// Scoped CPU zone. JONO_EVENT() is named after the enclosing function; JONO_EVENT("Name") needs a string literal.
#define JONO_EVENT(...) ZoneNamedN(JONO_CONCAT(jono_zone_, __LINE__), ::Profiling::Detail::zone_name(__VA_ARGS__), true)
// Scoped CPU zone with a name built at runtime. Tracy copies the name, so a temporary string is fine. Costs more than JONO_EVENT.
#define JONO_EVENT_DYNAMIC(name) ZoneTransientN(JONO_CONCAT(jono_dynamic_zone_, __LINE__), name, true)
// Names the calling thread in Tracy (and for the OS/debugger). The name is copied.
#define JONO_THREAD(name) ::tracy::SetThreadName(name)
// Marks the end of a frame. JONO_FRAME() is the main frame; JONO_FRAME("Name") is a secondary frame set (string literal).
#define JONO_FRAME(...) ::tracy::Profiler::SendFrameMark(::Profiling::Detail::zone_name(__VA_ARGS__))
// Discontinuous frame set: brackets one piece of work so Tracy gives it its own frame timeline and statistics.
// Start and end must get the same pointer (Tracy compares addresses), so pass a named constant, not two literals.
#define JONO_FRAME_START(name) FrameMarkStart(name)
#define JONO_FRAME_END(name) FrameMarkEnd(name)
#else
#define JONO_EVENT(...)
#define JONO_EVENT_DYNAMIC(name)
#define JONO_THREAD(name)
#define JONO_FRAME(...)
#define JONO_FRAME_START(name)
#define JONO_FRAME_END(name)
#endif

#define JONO_NEW(TypeName, ...) new TypeName(__VA_ARGS__)

#define JONO_INLINE inline

#ifdef CORE_DLL
#ifdef CORE_EXPORTS
#define CORE_API __declspec(dllexport)
#else
#define CORE_API __declspec(dllimport)
#endif
#else
#define CORE_API
#endif

namespace enki
{
class TaskScheduler;
}

namespace Tasks
{

CORE_API enki::TaskScheduler* get_scheduler();

}

#include "Asserts.h"
#include "Hash.h"
#include "Types.h"
#include "Thread.h"
