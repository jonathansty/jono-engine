#pragma once

#include "singleton.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

class IFileStream;
class TypeMetaData;

namespace hlslpp
{
struct float2;
struct float3;
struct float4;
struct quaternion;
} // namespace hlslpp

enum class FieldType : u8
{
    Bool,
    S32,
    U32,
    S64,
    U64,
    F32,
    F64,
    String,
    Float2,
    Float3,
    Float4,
    Quat,
    Enum,
    Struct,
    Unknown
};

CORE_API char const* field_type_to_string(FieldType type);

struct CORE_API FieldMetaData
{
    char const* name = nullptr;
    FieldType type = FieldType::Unknown;
    std::size_t offset = 0;
    std::size_t size = 0;
    TypeMetaData const* (*get_struct_type_fn)() = nullptr;
    bool read_only = false;

    TypeMetaData const* get_struct_type() const
    {
        return get_struct_type_fn ? get_struct_type_fn() : nullptr;
    }

    void* get_ptr(void* instance) const
    {
        return static_cast<u8*>(instance) + offset;
    }

    void const* get_ptr(void const* instance) const
    {
        return static_cast<u8 const*>(instance) + offset;
    }
};

class CORE_API TypeMetaData
{
public:
    void* (*m_construct_fn)(void*) = nullptr;
    void (*m_destruct_fn)(void*) = nullptr;
    void (*m_serialize_fn)(IFileStream* data, void*) = nullptr;
    TypeMetaData const* (*m_get_base_type_fn)() = nullptr;

    char const* m_name = nullptr;
    char const* m_path = nullptr;
    u64 m_type_id = 0;
    std::size_t m_size = 0;

    std::vector<FieldMetaData> m_fields;

    TypeMetaData const* get_base_type() const
    {
        return m_get_base_type_fn ? m_get_base_type_fn() : nullptr;
    }

    bool is_derived_from(TypeMetaData const* base) const;
    FieldMetaData const* find_field(std::string_view field_name, bool include_base = true) const;

    template <typename Fn>
    void for_each_field(Fn&& fn, bool include_base = true) const
    {
        if (include_base)
        {
            if (TypeMetaData const* base = get_base_type(); base)
            {
                base->for_each_field(fn, true);
            }
        }
        for (FieldMetaData const& field : m_fields)
        {
            fn(field);
        }
    }
};

namespace TypeDetail
{

template <typename T, typename = void>
struct HasStaticType : std::false_type
{
};

template <typename T>
struct HasStaticType<T, std::void_t<decltype(T::get_static_type())>> : std::true_type
{
};

template <typename T, typename = void>
struct HasSuper : std::false_type
{
};

template <typename T>
struct HasSuper<T, std::void_t<typename T::Super>> : std::true_type
{
};

template <typename T>
constexpr FieldType deduce_field_type()
{
    using CleanT = std::remove_cv_t<T>;
    if constexpr (std::is_same_v<CleanT, bool>)
        return FieldType::Bool;
    else if constexpr (std::is_same_v<CleanT, s32>)
        return FieldType::S32;
    else if constexpr (std::is_same_v<CleanT, u32>)
        return FieldType::U32;
    else if constexpr (std::is_same_v<CleanT, s64>)
        return FieldType::S64;
    else if constexpr (std::is_same_v<CleanT, u64>)
        return FieldType::U64;
    else if constexpr (std::is_same_v<CleanT, f32>)
        return FieldType::F32;
    else if constexpr (std::is_same_v<CleanT, f64>)
        return FieldType::F64;
    else if constexpr (std::is_same_v<CleanT, std::string>)
        return FieldType::String;
    else if constexpr (std::is_same_v<CleanT, hlslpp::float2>)
        return FieldType::Float2;
    else if constexpr (std::is_same_v<CleanT, hlslpp::float3>)
        return FieldType::Float3;
    else if constexpr (std::is_same_v<CleanT, hlslpp::float4>)
        return FieldType::Float4;
    else if constexpr (std::is_same_v<CleanT, hlslpp::quaternion>)
        return FieldType::Quat;
    else if constexpr (std::is_enum_v<CleanT>)
        return FieldType::Enum;
    else if constexpr (HasStaticType<CleanT>::value)
        return FieldType::Struct;
    else
        return FieldType::Unknown;
}

template <typename T>
auto deduce_base_type_fn() -> TypeMetaData const* (*)()
{
    if constexpr (HasSuper<T>::value)
    {
        using BaseT = typename T::Super;
        if constexpr (HasStaticType<BaseT>::value)
        {
            return []() -> TypeMetaData const* { return BaseT::get_static_type(); };
        }
        else
        {
            return nullptr;
        }
    }
    else
    {
        return nullptr;
    }
}

} // namespace TypeDetail

class CORE_API TypeManager final : public TSingleton<TypeManager, true>
{
public:
    TypeManager();
    ~TypeManager() override;

    TypeManager(TypeManager const&) = delete;
    TypeManager& operator=(TypeManager const&) = delete;

    TypeMetaData* add_type(char const* type_path);
    void remove_type(char const* type_path);

    TypeMetaData* find_type(std::string_view name);
    TypeMetaData const* find_type(std::string_view name) const;
    TypeMetaData const* find_type_by_id(u64 type_id) const;

    std::vector<TypeMetaData const*> get_all_types() const;
    std::vector<TypeMetaData const*> get_derived_types(TypeMetaData const* base_type) const;

    // Allocates and deserializes a new instance of type_path.
    void* serialize_object(std::string_view type_path, IFileStream* data);

    // Deserializes into an ALREADY-CONSTRUCTED destination object (no placement-new).
    void* serialize_object(std::string_view type_path, void* dst, IFileStream* data);

    // Default field-driven serialization for types that registered fields.
    static void serialize_fields(TypeMetaData const* meta, IFileStream* stream, void* obj);

    template <typename T>
    T* create_object(std::string_view name)
    {
        if (TypeMetaData const* obj = find_type(name); obj)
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
        if (!data)
        {
            return nullptr;
        }
        if constexpr (TypeDetail::HasStaticType<T>::value)
        {
            if (!data->is_derived_from(T::get_static_type()))
            {
                return nullptr;
            }
        }
        return static_cast<T*>(create_object(data));
    }

    void* create_object(TypeMetaData const* data)
    {
        ASSERT(data && data->m_construct_fn);
        if (data && data->m_construct_fn)
        {
            return data->m_construct_fn(nullptr);
        }
        return nullptr;
    }

    template <typename T>
    static T* cast(void* obj, TypeMetaData const* obj_type)
    {
        if (!obj || !obj_type)
        {
            return nullptr;
        }
        if constexpr (TypeDetail::HasStaticType<T>::value)
        {
            if (!obj_type->is_derived_from(T::get_static_type()))
            {
                return nullptr;
            }
        }
        return static_cast<T*>(obj);
    }

private:
    std::unordered_map<std::string, TypeMetaData> m_types;
    std::unordered_map<u64, TypeMetaData*> m_types_by_id;
};

#include "FileStream_i.h"
#include "TypeRegistration.h"

#define REGISTER_TYPE(Path, TypeName)                                                                               \
    TypeRegistrationHelper<TypeName> g_type_register_##TypeName = TypeRegistrationHelper<TypeName>(Path, #TypeName); \
    TypeMetaData const* TypeName::get_static_type()                                                                 \
    {                                                                                                               \
        return g_type_register_##TypeName.m_data;                                                                    \
    }                                                                                                               \
    TypeMetaData const* TypeName::get_type() const                                                                  \
    {                                                                                                               \
        return TypeName::get_static_type();                                                                         \
    }

#define REGISTER_TYPE_WITH_FIELDS(Path, TypeName, SetupFn)                                                                   \
    TypeRegistrationHelper<TypeName> g_type_register_##TypeName = TypeRegistrationHelper<TypeName>(Path, #TypeName, SetupFn); \
    TypeMetaData const* TypeName::get_static_type()                                                                          \
    {                                                                                                                        \
        return g_type_register_##TypeName.m_data;                                                                             \
    }                                                                                                                        \
    TypeMetaData const* TypeName::get_type() const                                                                           \
    {                                                                                                                        \
        return TypeName::get_static_type();                                                                                  \
    }

#define CLASS_BASE(ClassName)                                      \
public:                                                            \
    static class TypeMetaData const* get_static_type();            \
    virtual class TypeMetaData const* get_type() const;            \
    static void serialize(class IFileStream* data, ClassName* obj) \
    {                                                              \
        obj->serialize(data);                                      \
    }                                                              \
    void serialize(class IFileStream* data);

// Same as CLASS_BASE, but get_type() is marked override (CLASS_BASE declares it virtual).
#define CLASS(ClassName, BaseClass)                                \
public:                                                            \
    using Super = BaseClass;                                       \
    static class TypeMetaData const* get_static_type();            \
    class TypeMetaData const* get_type() const override;           \
    static void serialize(class IFileStream* data, ClassName* obj) \
    {                                                              \
        obj->serialize(data);                                      \
    }                                                              \
    void serialize(class IFileStream* data);

#define SERIALIZE_FN(TypeName) void TypeName::serialize(IFileStream* file_stream)
#define SERIALIZE_PROPERTY(PropertyName) file_stream->read_property(#PropertyName, this->m_##PropertyName)
#define SERIALIZE_CONTAINER(PropertyName) reinterpret_cast<YamlStream*>(file_stream)->read_container<decltype(this->m_##PropertyName)::value_type>(#PropertyName, this->m_##PropertyName)
#define SERIALIZE_SUPER() Super::serialize(file_stream)
