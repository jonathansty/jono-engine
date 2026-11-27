#include "engine.pch.h"
#include "Component.h"

#ifdef ENABLE_RTTR
#include <rttr/policy.h>

using namespace Framework;

RTTR_REGISTRATION
{
    using namespace rttr;
    registration::class_<Component>("Component")
        .constructor<>()(
            rttr::policy::ctor::as_raw_ptr)
        .property("Active", &Component::m_active);
}
#endif

namespace Framework
{
Component::Component() = default;
Component::~Component() = default;
} // namespace Framework
