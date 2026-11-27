#pragma once

template <typename T>
struct TypeRegistrationHelper
{
public:
    TypeRegistrationHelper(char const* type_path, char const* type_name);

    ~TypeRegistrationHelper();

    TypeMetaData* m_data = nullptr;
    char const* m_path = nullptr;
};

#include "TypeRegistration.inl"
