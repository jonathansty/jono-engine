#pragma once

#include "Resource.h"

template <typename ResourceT, typename InitT = NoInit>
class TCachedResource : public Resource
{
public:
    using init_parameters = InitT;

    inline static std::mutex s_resources_lock;
    inline static std::list<TCachedResource<ResourceT, InitT>*> s_resources;

    JONO_INLINE TCachedResource(InitT init_options = InitT())
      : m_init(init_options)
    {
        std::lock_guard lk = std::lock_guard(s_resources_lock);
        s_resources.push_back(this);
    }

    JONO_INLINE TCachedResource(TCachedResource const& rhs)
      : m_resource(rhs.m_resource)
      , m_init(rhs.m_init)
    {
    }

    ~TCachedResource() override
    {
        std::lock_guard lk = std::lock_guard(s_resources_lock);
        auto it = std::find(s_resources.begin(), s_resources.end(), this);
        if (it != s_resources.end())
        {
            s_resources.erase(it);
        }
    }

    JONO_INLINE ResourceT* operator->()
    {
        return m_resource.get();
    }

    JONO_INLINE ResourceT const* operator*() const
    {
        return m_resource.get();
    }

    JONO_INLINE ResourceT* operator*()
    {
        return m_resource.get();
    }

    JONO_INLINE ResourceT const* get() const
    {
        return m_resource.get();
    }

    JONO_INLINE ResourceT* get()
    {
        return m_resource.get();
    }

    JONO_INLINE TCachedResource& operator=(TCachedResource const& rhs)
    {
        m_resource = rhs.m_resource;
        m_init = rhs.m_init;
        return *this;
    }

    JONO_INLINE operator bool() const
    {
        return m_resource != nullptr;
    }

    InitT const& get_init_parameters() const { return m_init; }

    std::string get_name() const override { return m_init.to_string(); }

protected:
    std::shared_ptr<ResourceT> m_resource;

private:
    InitT m_init;
};
