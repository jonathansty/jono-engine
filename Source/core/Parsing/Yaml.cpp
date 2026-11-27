#include "core.pch.h"
#include "Yaml.h"

#include "GlobalContext.h"
#include "PlatformIO.h"
#include "Logging.h"

#include "mini-yaml/MiniYaml.hpp"

namespace Yaml
{

struct TextReadStream
{
    char const* data = nullptr;
    u32 size = 0;
    u32 idx = 0;

    bool read_line(std::string_view& out_view)
    {
        if (idx >= size)
        {
            return false;
        }

        if (data[idx] == '\n')
        {
            return false;
        }

        u32 start = idx;
        u32 end = start;
        while (data[end] != '\n')
        {
            ++end;
        }

        // Update idx
        idx = end + 1;

        out_view = std::string_view(data + start, data + end);
        return true;
    }
};

Document::Document(char const* path)
  : m_data(nullptr)
{
    IO::IPlatformIO* io = get_global_context()->m_platform_io;

    IO::IFileRef file = io->open_file(path, IO::Mode::Read, false);
    if (file)
    {
        u64 size = file->get_size();

        m_data = new char[size + 1];
        memset(m_data, 0, size + 1);
        u32 read_bytes = file->read(m_data, static_cast<u32>(size));

        try
        {
            Yaml::Parse(m_root, m_data, read_bytes);
            m_is_valid = true;
        }
        catch (Yaml::ParsingException const& e)
        {
            LOG_ERROR(IO, "Failed to parse yaml: {}", e.what());
            m_is_valid = false;
        }
    }
}

Document::~Document()
{
    if (m_data)
    {
        delete[] m_data;
        m_data = nullptr;
    }
}

} // namespace Yaml
