#pragma once

template <typename T>
void safe_delete(T*& obj)
{
    if (obj)
    {
        delete obj;
        obj = nullptr;
    }
}

template <typename T, bool LazyCreate = false>
class TSingleton
{
public:
    TSingleton() = default;
    virtual ~TSingleton() = default;

    static T* instance();
    static bool is_created() { return s_obj != nullptr; }

    static void create();
    static void shutdown();

private:
    inline static T* s_obj = nullptr;
};

template <typename T, bool LazyCreate>
void TSingleton<T, LazyCreate>::shutdown()
{
    ASSERTMSG(s_obj, "Singleton was never created! This is an invalid shutdown.");
    delete s_obj;
    s_obj = nullptr;
}

template <typename T, bool LazyCreate>
T* TSingleton<T, LazyCreate>::instance()
{
    if constexpr (LazyCreate)
    {
        if (!s_obj)
        {
            create();
        }
    }
    else
    {
        ASSERT(s_obj);
    }
    return s_obj;
}

template <typename T, bool LazyCreate>
void TSingleton<T, LazyCreate>::create()
{
    ASSERTMSG(!s_obj, "Singleton already contains an instance. Double create called!");
    s_obj = JONO_NEW(T);
}
