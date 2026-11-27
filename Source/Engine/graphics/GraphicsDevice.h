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

        GlobalContext* ctx = GetGlobalContext();
        ASSERT(ctx->m_TypeManager);
        ASSERT(!ctx->m_RenderInterface);

        m_RenderInterface = ctx->m_TypeManager->CreateObject<IRenderInterface>("/Types/Dx11RenderInterface");
        if (!m_RenderInterface)
        {
            return false;
        }

        ctx->m_RenderInterface = m_RenderInterface;
        GetRI()->Init();
        return true;
    }

    void Shutdown()
    {
        if (!m_RenderInterface)
        {
            return;
        }

        GetRI()->Shutdown();
        delete m_RenderInterface;
        m_RenderInterface = nullptr;
        GetGlobalContext()->m_RenderInterface = nullptr;
    }

    RenderInterface* GetRenderInterface() const
    {
        return reinterpret_cast<RenderInterface*>(m_RenderInterface);
    }

private:
    IRenderInterface* m_RenderInterface = nullptr;
};

} // namespace Graphics
