#pragma once

void Dx11RenderContext::set_index_buffer(GraphicsResourceHandle const& buffer, DXGI_FORMAT format, uint32_t offset)
{
    if (buffer == GraphicsResourceHandle::invalid())
    {
        m_context->IASetIndexBuffer(nullptr, format, offset);
    }
    else
    {
        m_context->IASetIndexBuffer(m_owner->get_raw_buffer(buffer), format, offset);
    }
}

void Dx11RenderContext::set_input_layout(GraphicsResourceHandle const& input_layout)
{
    if (m_prev_render_state.input_layout != input_layout)
    {
        m_context->IASetInputLayout(m_owner->get_raw_input_layout(input_layout));
    }
    m_prev_render_state.input_layout = input_layout;
}

void Dx11RenderContext::set_viewport(Viewport const& vp)
{
    D3D11_VIEWPORT dx11_vp = { vp.x, vp.y, vp.width, vp.height, vp.min_z, vp.max_z };
    m_context->RSSetViewports(1, &dx11_vp);
}

void Dx11RenderContext::set_scissor_rects(Span<Rect> rects)
{
    D3D11_RECT dx11_rects[16];
    size_t num_rects = std::min<size_t>(16, rects.size());
    for (size_t i = 0; i < num_rects; ++i)
    {
        Rect const& r = rects[i];
        dx11_rects[i] = D3D11_RECT{
            static_cast<LONG>(r.top_left_x),
            static_cast<LONG>(r.top_left_y),
            static_cast<LONG>(r.bottom_right_x),
            static_cast<LONG>(r.bottom_right_y)
        };
    }
    m_context->RSSetScissorRects(static_cast<UINT>(num_rects), dx11_rects);
}

void Dx11RenderContext::set_primitive_topology(PrimitiveTopology topology)
{
    m_context->IASetPrimitiveTopology(get_dx11_primitive_topology(topology));
}

void Dx11RenderContext::execute_compute_item(ComputeItem const& item)
{
    execute_compute_items({ item });
}

void Dx11RenderContext::set_rasterizer_state(GraphicsResourceHandle rs)
{
    ASSERT(rs.data.type == GraphicsResourceType::RasterizerState);
    if (m_prev_render_state.rs != rs)
    {
        m_context->RSSetState(m_owner->get_raw_resource_as<ID3D11RasterizerState>(rs));
    }
    m_prev_render_state.rs = rs;
}

void Dx11RenderContext::set_pixel_shader(ID3D11PixelShader* ps)
{
    if (m_prev_render_state.ps != ps)
    {
        m_context->PSSetShader(ps, nullptr, 0);
    }
    m_prev_render_state.ps = ps;
}

void Dx11RenderContext::set_vertex_shader(ID3D11VertexShader* vs)
{
    if (m_prev_render_state.vs != vs)
    {
        m_context->VSSetShader(vs, nullptr, 0);
    }
    m_prev_render_state.vs = vs;
}

inline void Dx11RenderContext::set_depth_stencil_state(GraphicsResourceHandle dss, uint32_t stencil_ref)
{
    ASSERT(dss.get_type() == GraphicsResourceType::DepthStencilState);
    m_context->OMSetDepthStencilState(m_owner->get_raw_resource_as<ID3D11DepthStencilState>(dss), static_cast<UINT>(stencil_ref));
}

inline void Dx11RenderContext::set_blend_state(GraphicsResourceHandle bs, std::array<f32, 4> blend_factor, uint32_t sample_mask)
{
    ASSERT(bs.get_type() == GraphicsResourceType::BlendState);
    m_context->OMSetBlendState(m_owner->get_raw_resource_as<ID3D11BlendState>(bs), blend_factor.data(), sample_mask);
}

inline void Dx11RenderContext::set_viewports(Span<Viewport> vps)
{
    std::array<D3D11_VIEWPORT, 16> viewports;
    ASSERT(vps.size() < viewports.size());
    for (size_t i = 0; i < std::min(vps.size(), viewports.size()); ++i)
    {
        viewports[i].TopLeftX = vps[i].x;
        viewports[i].TopLeftY = vps[i].y;
        viewports[i].Width = vps[i].width;
        viewports[i].Height = vps[i].height;
        viewports[i].MinDepth = vps[i].min_z;
        viewports[i].MaxDepth = vps[i].max_z;
    }

    m_context->RSSetViewports(static_cast<UINT>(vps.size()), viewports.data());
}

void Dx11RenderContext::set_vertex_buffers(uint32_t start_slot, Span<GraphicsResourceHandle const> buffers, Span<UINT const> strides, Span<UINT const> offsets)
{
    if (buffers.size() == 0)
    {
        m_context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
    }
    else
    {
        // #TODO: Set as an array rather than each buffer independently
        uint32_t slot = start_slot;
        size_t j = 0;
        for (GraphicsResourceHandle const& handle : buffers)
        {
            UINT raw_strides = strides[j];
            UINT raw_offsets = offsets[j];
            ID3D11Buffer* b = m_owner->get_raw_buffer(handle);
            m_context->IASetVertexBuffers(slot, 1, &b, &raw_strides, &raw_offsets);
        }
    }
}

Texture2DDesc Dx11RenderInterface::get_texture_2d_desc(GraphicsResourceHandle const& resource) const
{
    ID3D11Texture2D* tex = get_raw_texture_2d(resource);

    Texture2DDesc desc{};
    tex->GetDesc(&desc);

    return desc;
}

void Dx11RenderContext::draw_indexed(uint32_t index_count, uint32_t index_offset, uint32_t vertex_offset)
{
    m_context->DrawIndexed(static_cast<UINT>(index_count), static_cast<UINT>(index_offset), static_cast<UINT>(vertex_offset));
}

void Dx11RenderContext::draw(uint32_t vertex_count, uint32_t vertex_start_location)
{
    m_context->Draw(vertex_count, vertex_start_location);
}
