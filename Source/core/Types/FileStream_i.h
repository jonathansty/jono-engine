#pragma once

#include "Types/TypeManager.h"

#include "Parsing/mini-yaml/MiniYaml.hpp"

enum class SerializationMode
{
    Read,
    Write
};

template <typename Container>
struct is_container : std::false_type
{
};
template <typename... Ts>
struct is_container<std::vector<Ts...>> : std::true_type
{
};
template <typename T, std::size_t N>
struct is_container<std::array<T, N>> : std::true_type
{
};

class IFileStream
{
public:
    IFileStream() = default;
    virtual ~IFileStream() = default;

    template <typename T, std::enable_if_t<std::is_class<T>::value && !is_container<T>::value, bool> = true>
    bool read_property(char const* property_name, T& property_value)
    {
        TypeMetaData const* meta = T::get_static_type();
        return read_object(property_name, meta, reinterpret_cast<void*>(&property_value));
    }

    template <typename T, std::size_t N, std::enable_if_t<is_container<T>::value, bool> = true>
    bool read_property(char const* property_name, std::array<T, N>& property_value)
    {
        return false;
    }

    template <typename T, std::enable_if_t<is_container<T>::value, bool> = true>
    bool read_property(char const* property_name, std::vector<T>& property_value)
    {
        return false;
    }

    // Specialization to handle enum classes, they are serialized as u32
    template <typename T, std::enable_if_t<std::is_enum<T>::value, bool> = true>
    bool read_property(char const* property_name, T& property_value)
    {
        u32 value = static_cast<u32>(property_value);
        bool result = read_property(property_name, value);
        if (result)
        {
            property_value = static_cast<T>(value);
        }
        return result;
    }

    template <typename T, std::enable_if_t<std::is_fundamental<T>::value, bool> = true>
    bool read_property(char const* property_name, T& property_value);

    template <>
    bool read_property(char const* property_name, std::string& property_value) { return this->read_string_property(property_name, property_value); }
    template <>
    bool read_property(char const* property_name, int& property_value) { return this->read_int_property(property_name, property_value); }
    template <>
    bool read_property(char const* property_name, float& property_value) { return this->read_float_property(property_name, property_value); }
    template <>
    bool read_property(char const* property_name, double& property_value) { return this->read_double_property(property_name, property_value); }
    template <>
    bool read_property(char const* property_name, bool& property_value) { return this->read_bool_property(property_name, property_value); }
    template <>
    bool read_property(char const* property_name, unsigned int& property_value) { return this->read_uint_property(property_name, property_value); }

    virtual bool read_object(char const* property_name, TypeMetaData const* meta, void* obj) { return false; }
    virtual bool read_string_property(char const* property_name, std::string& property_value) { return false; }
    virtual bool read_float_property(char const* property_name, float& property_value) { return false; }
    virtual bool read_double_property(char const* property_name, double& property_value) { return false; }
    virtual bool read_int_property(char const* property_name, int& property_value) { return false; }
    virtual bool read_bool_property(char const* property_name, bool& property_value) { return false; }
    virtual bool read_uint_property(char const* property_name, unsigned int& property_value) { return false; }

    SerializationMode get_mode() const { return m_mode; }

protected:
    SerializationMode m_mode = SerializationMode::Read;
};
