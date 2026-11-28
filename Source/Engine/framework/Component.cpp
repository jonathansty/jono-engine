#include "engine.pch.h"
#include "Component.h"

namespace Framework
{

void Component::register_fields(TypeBuilder<Component>& builder)
{
    builder.field("active", &Component::m_active);
}

REGISTER_TYPE_WITH_FIELDS("/Types/Framework/Component", Component, &Component::register_fields);

SERIALIZE_FN(Component)
{
    TypeManager::serialize_fields(get_static_type(), file_stream, this);
}

Component::Component() = default;
Component::~Component() = default;

} // namespace Framework
