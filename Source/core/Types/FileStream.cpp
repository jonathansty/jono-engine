#include "core.pch.h"
#include "FileStream.h"
#include "Logging.h"

YamlStream::YamlStream(char const* data, u32 size)
  : IFileStream()
{
    m_mode = SerializationMode::Read;

    try
    {
        Yaml::Parse(m_document, data, size);
        m_current = m_document;

        m_is_valid = true;
    }
    catch (Yaml::ParsingException const& e)
    {
        LOG_ERROR(IO, "Failed to parse yaml: {}", e.what());
        m_is_valid = false;
    }
}

YamlStream::~YamlStream() = default;

bool YamlStream::read_object(char const* property_name, TypeMetaData const* meta, void* obj)
{
    ScopedRead scope_read = ScopedRead(m_current, property_name);
    if (m_current.IsNone())
    {
        return false;
    }

    if (meta && meta->m_serialize_fn)
    {
        meta->m_serialize_fn(this, obj);
        return true;
    }
    return false;
}
