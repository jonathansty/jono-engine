#pragma once

class IRenderInterface
{
public:
    virtual ~IRenderInterface() = default;

private:
    // TODO
};

#include "DX11/Dx11RenderInterface.h"
using RenderInterface = Dx11RenderInterface;
using RenderContext = Dx11RenderContext;

extern RenderInterface* get_ri();
