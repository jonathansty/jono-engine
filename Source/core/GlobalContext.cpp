#include "core.pch.h"
#include "GlobalContext.h"

static GlobalContext s_global_context{};
GlobalContext* get_global_context()
{
    return &s_global_context;
}
