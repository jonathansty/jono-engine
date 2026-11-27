
template <typename T>
TypeRegistrationHelper<T>::TypeRegistrationHelper(char const* type_path, char const* type_name)
  : m_path(type_path)
{
    m_data = TypeManager::instance()->add_type(m_path);

    m_data->m_name = type_name;
    m_data->m_path = type_path;
    m_data->m_construct_fn = [](void* dest) -> void*
    {
        if (dest)
        {
            return new (dest) T();
        }
        else
        {
            return new T();
        }
    };

    m_data->m_serialize_fn = [](IFileStream* ini_stream, void* data)
    { T::serialize(ini_stream, static_cast<T*>(data)); };
}

template <typename T>
TypeRegistrationHelper<T>::~TypeRegistrationHelper()
{
    TypeManager::instance()->remove_type(m_path);
}
