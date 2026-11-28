
template <typename T>
TypeRegistrationHelper<T>::TypeRegistrationHelper(char const* type_path, char const* type_name, SetupFn setup_fn)
  : m_path(type_path)
{
    m_data = TypeManager::instance()->add_type(m_path);

    m_data->m_name = type_name;
    m_data->m_path = type_path;
    m_data->m_size = sizeof(T);
    m_data->m_get_base_type_fn = TypeDetail::deduce_base_type_fn<T>();
    m_data->m_construct_fn = [](void* dest) -> void*
    {
        if (dest)
        {
            return new (dest) T();
        }
        return new T();
    };
    m_data->m_destruct_fn = [](void* obj)
    {
        delete static_cast<T*>(obj);
    };

    m_data->m_serialize_fn = [](IFileStream* stream, void* data)
    {
        T::serialize(stream, static_cast<T*>(data));
    };

    if (setup_fn)
    {
        TypeBuilder<T> builder(m_data);
        setup_fn(builder);
    }
}

template <typename T>
TypeRegistrationHelper<T>::~TypeRegistrationHelper()
{
    if (TypeManager::is_created())
    {
        TypeManager::instance()->remove_type(m_path);
    }
}
