#pragma once

#include "mini-yaml/MiniYaml.hpp"

namespace Yaml
{

class Document final
{
public:
    Document(char const* path);

    ~Document();

    Document(Document const&) = delete;
    Document& operator=(Document const&) = delete;

    Yaml::Node& get_root() { return m_root; }

    bool is_valid() const { return m_is_valid; }

private:
    char* m_data = nullptr;
    bool m_is_valid = false;
    Yaml::Node m_root;
};

} // namespace Yaml
