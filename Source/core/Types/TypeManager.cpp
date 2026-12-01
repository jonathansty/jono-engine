#include "core.pch.h"

#include "TypeManager.h"

char const* field_type_to_string(FieldType type)
{
    switch (type)
    {
        case FieldType::Bool:
            return "bool";
        case FieldType::S32:
            return "s32";
        case FieldType::U32:
            return "u32";
        case FieldType::S64:
            return "s64";
        case FieldType::U64:
            return "u64";
        case FieldType::F32:
            return "f32";
        case FieldType::F64:
            return "f64";
        case FieldType::String:
            return "std::string";
        case FieldType::Float2:
            return "float2";
        case FieldType::Float3:
            return "float3";
        case FieldType::Float4:
            return "float4";
        case FieldType::Quat:
            return "quaternion";
        case FieldType::Enum:
            return "enum";
        case FieldType::Struct:
            return "struct";
        case FieldType::Unknown:
        default:
            return "unknown";
    }
}

bool TypeMetaData::is_derived_from(TypeMetaData const* base) const
{
    if (!base)
    {
        return false;
    }

    TypeMetaData const* current = this;
    while (current)
    {
        if (current == base || (current->m_type_id != 0 && current->m_type_id == base->m_type_id))
        {
            return true;
        }
        current = current->get_base_type();
    }
    return false;
}

FieldMetaData const* TypeMetaData::find_field(std::string_view field_name, bool include_base) const
{
    for (FieldMetaData const& field : m_fields)
    {
        if (field.name && field_name == field.name)
        {
            return &field;
        }
    }

    if (include_base)
    {
        if (TypeMetaData const* base = get_base_type(); base)
        {
            return base->find_field(field_name, true);
        }
    }

    return nullptr;
}

TypeManager::TypeManager() = default;
TypeManager::~TypeManager() = default;

TypeMetaData* TypeManager::add_type(char const* type_path)
{
    std::string key(type_path);
    u64 const id = Hash::fnv1a(key, 0);

    TypeMetaData& meta = m_types[key];
    meta = {};
    meta.m_path = type_path;
    meta.m_type_id = id;
    m_types_by_id[id] = &meta;
    return &meta;
}

void TypeManager::remove_type(char const* type_path)
{
    if (!type_path)
    {
        return;
    }
    std::string key(type_path);
    if (auto it = m_types.find(key); it != m_types.end())
    {
        m_types_by_id.erase(it->second.m_type_id);
        m_types.erase(it);
    }
}

TypeMetaData* TypeManager::find_type(std::string_view name)
{
    std::string key(name);
    if (auto it = m_types.find(key); it != m_types.end())
    {
        return &it->second;
    }
    return nullptr;
}

TypeMetaData const* TypeManager::find_type(std::string_view name) const
{
    std::string key(name);
    if (auto it = m_types.find(key); it != m_types.end())
    {
        return &it->second;
    }
    return nullptr;
}

TypeMetaData const* TypeManager::find_type_by_id(u64 type_id) const
{
    if (auto it = m_types_by_id.find(type_id); it != m_types_by_id.end())
    {
        return it->second;
    }
    return nullptr;
}

std::vector<TypeMetaData const*> TypeManager::get_all_types() const
{
    std::vector<TypeMetaData const*> result;
    result.reserve(m_types.size());
    for (auto const& [path, meta] : m_types)
    {
        result.push_back(&meta);
    }
    return result;
}

std::vector<TypeMetaData const*> TypeManager::get_derived_types(TypeMetaData const* base_type) const
{
    std::vector<TypeMetaData const*> result;
    if (!base_type)
    {
        return result;
    }

    for (auto const& [path, meta] : m_types)
    {
        if (&meta != base_type && meta.is_derived_from(base_type))
        {
            result.push_back(&meta);
        }
    }
    return result;
}

void* TypeManager::serialize_object(std::string_view type_path, IFileStream* data)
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

void* TypeManager::serialize_object(std::string_view type_path, void* dst, IFileStream* data)
{
    ASSERT(dst != nullptr);
    if (TypeMetaData* obj = find_type(type_path); obj && dst)
    {
        ASSERT(obj->m_serialize_fn);
        obj->m_serialize_fn(data, dst);
        return dst;
    }
    return nullptr;
}

void TypeManager::serialize_fields(TypeMetaData const* meta, IFileStream* stream, void* obj)
{
    if (!meta || !stream || !obj)
    {
        return;
    }

    meta->for_each_field(
        [stream, obj](FieldMetaData const& field)
        {
            void* ptr = field.get_ptr(obj);
            switch (field.type)
            {
                case FieldType::Bool:
                    stream->read_bool_property(field.name, *static_cast<bool*>(ptr));
                    break;
                case FieldType::S32:
                    stream->read_int_property(field.name, *static_cast<s32*>(ptr));
                    break;
                case FieldType::U32:
                    stream->read_uint_property(field.name, *static_cast<u32*>(ptr));
                    break;
                case FieldType::F32:
                    stream->read_float_property(field.name, *static_cast<f32*>(ptr));
                    break;
                case FieldType::F64:
                    stream->read_double_property(field.name, *static_cast<f64*>(ptr));
                    break;
                case FieldType::String:
                    stream->read_string_property(field.name, *static_cast<std::string*>(ptr));
                    break;
                case FieldType::Enum:
                {
                    u32 val = 0;
                    if (field.size == sizeof(u32))
                    {
                        val = *static_cast<u32*>(ptr);
                        if (stream->read_uint_property(field.name, val))
                        {
                            *static_cast<u32*>(ptr) = val;
                        }
                    }
                    break;
                }
                case FieldType::Struct:
                    if (TypeMetaData const* st = field.get_struct_type(); st)
                    {
                        stream->read_object(field.name, st, ptr);
                    }
                    break;
                default:
                    break;
            }
        },
        true);
}
