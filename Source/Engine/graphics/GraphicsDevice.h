#pragma once

#include "Graphics/RenderInterface.h"
#include "Core/GlobalContext.h"
#include "Core/Types/TypeManager.h"

namespace Graphics
{

class GraphicsDevice final
{
public:
    GraphicsDevice() = default;
    ~GraphicsDevice()
    {
        Shutdown();
    }

    GraphicsDevice(GraphicsDevice const&) = delete;
    GraphicsDevice& operator=(GraphicsDevice const&) = delete;

    bool Init()
    {
        if (m_RenderInterface)
        {
            return true;
        }

        GlobalContext* ctx = get_global_context();
        ASSERT(ctx->m_type_manager);
        ASSERT(!ctx->m_render_interface);

        m_RenderInterface = ctx->m_type_manager->create_object<IRenderInterface>("/Types/Dx11RenderInterface");
        if (!m_RenderInterface)
        {
            return false;
        }

        ctx->m_render_interface = m_RenderInterface;
        get_ri()->init();
        return true;
    }

    void Shutdown()
    {
        if (!m_RenderInterface)
        {
            return;
        }

        get_ri()->shutdown();
        delete m_RenderInterface;
        m_RenderInterface = nullptr;
        get_global_context()->m_render_interface = nullptr;
    }

    RenderInterface* GetRenderInterface() const
    {
        return reinterpret_cast<RenderInterface*>(m_RenderInterface);
    }

private:
    IRenderInterface* m_RenderInterface = nullptr;
};

} // namespace Graphics
