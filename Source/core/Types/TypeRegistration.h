#pragma once

#include <cstddef>

template <typename T>
class TypeBuilder final
{
public:
    explicit TypeBuilder(TypeMetaData* data)
      : m_data(data)
    {
    }

    template <typename MemberT>
    TypeBuilder& field(char const* name, MemberT T::* member_ptr, bool read_only = false)
    {
        T const* null_obj = nullptr;
        std::size_t const offset = reinterpret_cast<std::size_t>(&(null_obj->*member_ptr));

        FieldMetaData info;
        info.name = name;
        info.type = TypeDetail::deduce_field_type<MemberT>();
        info.offset = offset;
        info.size = sizeof(MemberT);
        info.read_only = read_only;
        if constexpr (TypeDetail::HasStaticType<MemberT>::value)
        {
            info.get_struct_type_fn = []() -> TypeMetaData const* { return MemberT::get_static_type(); };
        }
        m_data->m_fields.push_back(info);
        return *this;
    }

private:
    TypeMetaData* m_data = nullptr;
};

template <typename T>
struct TypeRegistrationHelper
{
public:
    using SetupFn = void (*)(TypeBuilder<T>&);

    TypeRegistrationHelper(char const* type_path, char const* type_name, SetupFn setup_fn = nullptr);

    ~TypeRegistrationHelper();

    TypeMetaData* m_data = nullptr;
    char const* m_path = nullptr;
};

#include "TypeRegistration.inl"
