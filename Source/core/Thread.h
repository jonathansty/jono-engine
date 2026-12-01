#pragma once

namespace Threading
{

// Wrapper to manage threads with a run loop
class Thread
{
public:
    JONO_INLINE Thread(char const* name);

    Thread(Thread const&) = delete;
    Thread& operator=(Thread const&) = delete;

    virtual ~Thread()
    {
        if (m_thread.joinable())
        {
            join();
        }
    }

    void terminate();

    void join();

    JONO_INLINE void execute();

    virtual void run() = 0;

    JONO_INLINE bool is_running() const { return m_running; }

protected:
    std::atomic<bool> m_running = false;

    std::thread const& get_thread() const { return m_thread; }
    std::string_view get_name() const { return m_name; }

private:
    std::string m_name;
    std::thread m_thread;
};

JONO_INLINE void Thread::execute()
{
    m_thread = std::thread([this]()
        { this->run(); });
}

JONO_INLINE void Thread::join()
{
    if (m_thread.joinable())
    {
        m_thread.join();
    }
}

JONO_INLINE void Thread::terminate()
{
    m_running = false;
}

JONO_INLINE Thread::Thread(char const* name)
  : m_running(false)
  , m_name(name)
{
}

} // namespace Threading
