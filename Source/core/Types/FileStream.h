#pragma once

#include "Parsing/mini-yaml/MiniYaml.hpp"
#include "FileStream_i.h"

class YamlStream final : public IFileStream
{
public:
    YamlStream(char const* data, u32 size);

    ~YamlStream() override;

    bool read_object(char const* property_name, TypeMetaData const* meta, void* obj) override;

    bool read_string_property(char const* property_name, std::string& out_value) override { return read_internal<std::string>(property_name, out_value); }
    bool read_int_property(char const* property_name, int& out_value) override { return read_internal<int>(property_name, out_value); }
    bool read_uint_property(char const* property_name, unsigned int& out_value) override { return read_internal<unsigned int>(property_name, out_value); }
    bool read_float_property(char const* property_name, float& out_value) override { return read_internal<float>(property_name, out_value); }
    bool read_double_property(char const* property_name, double& out_value) override { return read_internal<double>(property_name, out_value); }
    bool read_bool_property(char const* property_name, bool& out_value) override { return read_internal<bool>(property_name, out_value); }

    template <typename T>
    bool read_container(char const* property_name, std::vector<T>& out_container)
    {
        Yaml::Node n = m_current[property_name];
        if (!n.IsSequence())
        {
            return false;
        }

        for (auto it = n.Begin(); it != n.End(); it++)
        {
            Yaml::Node node = (*it).second;
            T value = node.As<T>();
            out_container.push_back(std::move(value));
        }
        return true;
    }

private:
    struct ScopedRead
    {
        ScopedRead(Yaml::Node& n, char const* property_name)
          : m_parent(n)
          , m_target_node(&n)
        {
            *m_target_node = m_parent[property_name];
        }

        ~ScopedRead()
        {
            *m_target_node = m_parent;
        }

        Yaml::Node m_parent;
        Yaml::Node* m_target_node = nullptr;
    };

    template <typename T>
    bool read_internal(char const* property_name, T& out_value)
    {
        Yaml::Node n = m_current[property_name];
        if (!n.IsNone())
        {
            out_value = n.As<T>();
            return true;
        }
        return false;
    }

    bool m_is_valid = false;
    Yaml::Node m_document;

    Yaml::Node m_current;
};
