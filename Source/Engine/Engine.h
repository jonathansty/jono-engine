#pragma once

#include "cli/CLI.h"
#include "core/Core.h"

#include <optick.h>

#ifdef ENGINE_DLL
#ifdef ENGINE_EXPORTS
#define ENGINE_API __declspec(dllexport)
#else
#define ENGINE_API __declspec(dllimport)
#endif
#else
#define ENGINE_API
#endif
