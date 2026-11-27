#include "core.pch.h"

#include "TypeManager.h"

TypeManager::TypeManager() = default;

TypeMetaData* TypeManager::find_type(std::string_view const& name)
{
    // Force a copy here
    std::string n = std::string(name);
    if (auto it = m_types.find(n); it != m_types.end())
    {
        return &it->second;
    }
    return nullptr;
}

void* TypeManager::serialize_object(std::string_view const& type_path, IFileStream* data)
{
    if (TypeMetaData* obj = find_type(type_path); obj)
    {
        ASSERT(obj->m_serialize_fn);

        void* type_data = obj->m_construct_fn(nullptr);
        obj->m_serialize_fn(data, type_data);
        return type_data;
    }
    return nullptr;
}

void* TypeManager::serialize_object(std::string_view const& type_path, void* dst, IFileStream* data)
{
    if (TypeMetaData* obj = find_type(type_path); obj)
    {
        ASSERT(obj->m_serialize_fn);

        void* type_data = obj->m_construct_fn(dst);
        obj->m_serialize_fn(data, type_data);
        return type_data;
    }
    return nullptr;
}

TypeManager::~TypeManager() = default;
