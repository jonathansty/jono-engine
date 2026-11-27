#pragma once

#include "singleton.h"

class IniStream;

class CORE_API TypeMetaData
{
public:
    void* (*m_construct_fn)(void*) = nullptr;

    void (*m_serialize_fn)(class IFileStream* data, void*) = nullptr;

    char const* m_name = nullptr;
    char const* m_path = nullptr;

    u32 m_size = 0;
};

class CORE_API TypeManager final : public TSingleton<TypeManager, true>
{
public:
    TypeManager();
    ~TypeManager() override;

    TypeManager(TypeManager const&) = delete;
    TypeManager const& operator=(TypeManager const&) = delete;

    TypeMetaData* add_type(char const* type_path)
    {
        m_types[type_path] = {};

        return &m_types[type_path];
    }

    void remove_type(char const* name)
    {
        m_types.erase(name);
    }

    TypeMetaData* find_type(std::string_view const& name);

    void* serialize_object(std::string_view const& type_path, IFileStream* data);

    void* serialize_object(std::string_view const& type_path, void* dst, IFileStream* data);

    template <typename T>
    T* create_object(std::string_view const& name)
    {
        if (TypeMetaData* obj = find_type(name); obj)
        {
            return create_object<T>(obj);
        }
        return nullptr;
    }

    template <typename T>
    T* create_object()
    {
        return create_object<T>(T::get_static_type());
    }

    template <typename T>
    T* create_object(TypeMetaData const* data)
    {
        // #TODO: Implement check to make sure T is either type or parent
        return reinterpret_cast<T*>(create_object(data));
    }

    void* create_object(TypeMetaData const* data)
    {
        ASSERT(data->m_construct_fn);
        if (data->m_construct_fn)
        {
            return data->m_construct_fn(nullptr);
        }
        return nullptr;
    }

private:
    std::unordered_map<std::string, TypeMetaData> m_types;
};

#include "FileStream.h"
#include "TypeRegistration.h"

#define ANON_VARIABLE(VarName) _ #VarName##__LINE__

#define REGISTER_TYPE(Path, TypeName)                                                                               \
    TypeRegistrationHelper<TypeName> _type_register_##TypeName = TypeRegistrationHelper<TypeName>(Path, #TypeName); \
    TypeMetaData const* TypeName::get_static_type()                                                                 \
    {                                                                                                               \
        return _type_register_##TypeName.m_data;                                                                    \
    }                                                                                                               \
    TypeMetaData const* TypeName::get_type()                                                                        \
    {                                                                                                               \
        return TypeName::get_static_type();                                                                         \
    }

#define CLASS_BASE(ClassName)                                      \
public:                                                            \
    static class TypeMetaData const* get_static_type();            \
    virtual class TypeMetaData const* get_type();                  \
    static void serialize(class IFileStream* data, ClassName* obj) \
    {                                                              \
        obj->serialize(data);                                      \
    }                                                              \
    void serialize(class IFileStream* data);

#define CLASS(ClassName, BaseClass) \
    using Super = BaseClass;        \
    CLASS_BASE(ClassName)

#define SERIALIZE_FN(TypeName) void TypeName::serialize(IFileStream* file_stream)
#define SERIALIZE_PROPERTY(PropertyName) file_stream->read_property<decltype(this->m_##PropertyName)>(#PropertyName, this->m_##PropertyName)
#define SERIALIZE_CONTAINER(PropertyName) reinterpret_cast<YamlStream*>(file_stream)->read_container<decltype(this->m_##PropertyName)::value_type>(#PropertyName, this->m_##PropertyName)
#define SERIALIZE_SUPER() Super::serialize(file_stream)
