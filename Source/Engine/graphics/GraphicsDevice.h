#pragma once

#include "Graphics/RenderInterface.h"
#include "core/GlobalContext.h"
#include "core/Types/TypeManager.h"

namespace Graphics
{

class GraphicsDevice final
{
public:
    GraphicsDevice() = default;
    ~GraphicsDevice()
    {
        shutdown();
    }

    GraphicsDevice(GraphicsDevice const&) = delete;
    GraphicsDevice& operator=(GraphicsDevice const&) = delete;

    bool init()
    {
        if (m_render_interface)
        {
            return true;
        }

        GlobalContext* ctx = get_global_context();
        ASSERT(ctx->m_type_manager);
        ASSERT(!ctx->m_render_interface);

        m_render_interface = ctx->m_type_manager->create_object<IRenderInterface>("/Types/Dx11RenderInterface");
        if (!m_render_interface)
        {
            return false;
        }

        ctx->m_render_interface = m_render_interface;
        get_ri()->init();
        return true;
    }

    void shutdown()
    {
        if (!m_render_interface)
        {
            return;
        }

        get_ri()->shutdown();
        delete m_render_interface;
        m_render_interface = nullptr;
        get_global_context()->m_render_interface = nullptr;
    }

    RenderInterface* get_render_interface() const
    {
        return reinterpret_cast<RenderInterface*>(m_render_interface);
    }

private:
    IRenderInterface* m_render_interface = nullptr;
};

} // namespace Graphics
