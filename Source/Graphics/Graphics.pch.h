#pragma once

#include <vector>

#include "core/Core.h"
#include "core/Memory.h"
#include "core/Array.h"
#include "core/Containers.h"
#include "core/Types/TypeManager.h"

#include "cli/CLI.h"
#include "cli/CommandLine.h"

#define USE_DX11

#ifdef USE_DX11
#include <wrl.h>
using Microsoft::WRL::ComPtr;
#include <d3d11_1.h>
#include <d3d11_4.h>
#include <wincodec.h>
#endif
