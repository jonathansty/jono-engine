#include "engine.pch.h"

#if FEATURE_D2D
#include "2DRenderContext.h"
#include "Renderer.h"

#include "Bitmap.h"
#include "core/TextureResource.h"
#include "Font.h"
#include "GameEngine.h"
#include "ShaderCache.h"

using hlslpp::float3x3;

namespace Graphics
{

D2DRenderContext::D2DRenderContext(Renderer* renderer, ID2D1Factory* factory, ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush, Font* font)
  : m_renderer(renderer)
  , m_factory(factory)
  , m_render_target(rt)
  , m_default_font(font)
  , m_brush(brush)
  , m_colour(1.0f, 1.0f, 1.0f, 1.0f)
  , m_font(font)
  , m_interpolation_mode(D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR)
  , m_world_matrix(float3x3::identity())
  , m_view_matrix(float3x3::identity())
  , m_total_vertices(0)
  , m_total_indices(0)
  , m_current_vertices(0)
  , m_current_indices(0)
{
    m_global_cb = ConstantBuffer::create(get_ri(), sizeof(Shaders::float4x4) + sizeof(Shaders::float4), true, BufferUsage::Dynamic);
}

D2DRenderContext::D2DRenderContext()
  : m_renderer(nullptr)
  , m_render_target(nullptr)
  , m_default_font(nullptr)
  , m_brush(nullptr)
  , m_colour(1.0f, 1.0f, 1.0f, 1.0f)
  , m_font(nullptr)
  , m_interpolation_mode(D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR)
  , m_world_matrix(float3x3::identity())
  , m_view_matrix(float3x3::identity())
  , m_total_vertices(0)
  , m_total_indices(0)
  , m_current_vertices(0)
  , m_current_indices(0)
  , m_global_cb(nullptr)
{
}

bool D2DRenderContext::begin_paint(Renderer* renderer, ID2D1Factory* factory, ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush, Font* font)
{
    UNREFERENCED_PARAMETER(factory);
    UNREFERENCED_PARAMETER(rt);
    UNREFERENCED_PARAMETER(brush);
    UNREFERENCED_PARAMETER(font);

    m_total_vertices = 0;
    m_total_indices = 0;
    m_draw_commands.clear();
    m_draw_commands.reserve(1024);

    if (renderer)
    {
        m_renderer = renderer;

        CD3D11_VIEWPORT viewport{};
        viewport.TopLeftX = 0.0f;
        viewport.TopLeftY = 0.0f;
        viewport.Width = static_cast<FLOAT>(m_renderer->get_drawable_width());
        viewport.Height = static_cast<FLOAT>(m_renderer->get_drawable_height());
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        m_projection_matrix = float4x4::orthographic(hlslpp::projection(hlslpp::frustum(viewport.TopLeftX, viewport.TopLeftX + viewport.Width, viewport.TopLeftY + viewport.Height, viewport.TopLeftY, 0.01f, 1.0f), hlslpp::zclip::zero));

        if (m_render_target)
        {
            m_render_target->BeginDraw();
            m_render_target->SetTransform(D2D1::Matrix3x2F::Identity());
        }
        if (m_brush)
        {
            // set black as initial brush color
            m_brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f));
        }
    }
    return true;
}

bool D2DRenderContext::end_paint()
{
    return true;
}

bool D2DRenderContext::draw_background(u32 color)
{
    DrawCmd cmd{};
    cmd.type = DrawCmd::Command::Clear;

    D2D1::ColorF* p_data = reinterpret_cast<D2D1::ColorF*>(cmd.data);
    *p_data = D2D1::ColorF(color >> 8, 1.0f);
    m_draw_commands.push_back(std::move(cmd));
    return true;
}

bool D2DRenderContext::draw_line(float2 p1, float2 p2, f32 stroke_width)
{
    float4x4 mat = hlslpp::mul(m_world_matrix, m_view_matrix);

    f32 width = hlslpp::mul(m_projection_matrix, stroke_width).x * 10.0f;

    float3 dir = float3(p2 - p1, 0.0f);
    float3 tangent = hlslpp::cross(dir, float3(0.0f, 0.0f, 1.0f));

    DrawCmd command{};
    command.idx_buffer = {
        // Top
        0, 1, 2,
        1, 3, 2
    };
    command.vertex_buffer = {
        SimpleVertex2D(Shaders::float2(p1 + tangent.xy * width * 0.5f), Shaders::float2({ 0.0f, 0.0f })),
        SimpleVertex2D(Shaders::float2(p2 + tangent.xy * width * 0.5f), Shaders::float2({ 0.0f, 0.0f })),
        SimpleVertex2D(Shaders::float2(p1 - tangent.xy * width * 0.5f), Shaders::float2({ 0.0f, 0.0f })),
        SimpleVertex2D(Shaders::float2(p2 - tangent.xy * width * 0.5f), Shaders::float2({ 0.0f, 0.0f })),
    };

    command.world_view_matrix = mat;
    command.colour = float4(m_colour.r, m_colour.g, m_colour.b, m_colour.a);

    // Transform vertices to new
    m_total_vertices += static_cast<u32>(command.vertex_buffer.size());
    m_total_indices += static_cast<u32>(command.idx_buffer.size());
    m_draw_commands.push_back(command);
    return true;
}

bool D2DRenderContext::draw_line(int x1, int y1, int x2, int y2)
{
    return draw_line(float2(static_cast<f32>(x1), static_cast<f32>(y1)), float2(static_cast<f32>(x2), static_cast<f32>(y2)), 1.0f);
}

bool D2DRenderContext::draw_polygon(std::vector<float2> const& pts_arr, u32 count, bool close, f64 stroke_width)
{
    UNREFERENCED_PARAMETER(stroke_width);

    if (count < 2)
    {
        return false;
    }

    for (u32 count_loop = 0; count_loop < count - 1; ++count_loop)
    {
        draw_line(static_cast<int>(pts_arr[count_loop].x), static_cast<int>(pts_arr[count_loop].y), static_cast<int>(pts_arr[count_loop + 1].x), static_cast<int>(pts_arr[count_loop + 1].y));
    }
    if (close)
    {
        draw_line(static_cast<int>(pts_arr[0].x), static_cast<int>(pts_arr[0].y), static_cast<int>(pts_arr[count - 1].x), static_cast<int>(pts_arr[count - 1].y));
    }

    return true;
}

bool D2DRenderContext::draw_polygon(std::vector<POINT> const& pts_arr, u32 count, bool close)
{
    if (count < 2)
    {
        return false;
    }

    for (u32 count_loop = 0; count_loop < count - 1; ++count_loop)
    {
        draw_line(pts_arr[count_loop].x, pts_arr[count_loop].y, pts_arr[count_loop + 1].x, pts_arr[count_loop + 1].y);
    }
    if (close)
    {
        draw_line(pts_arr[0].x, pts_arr[0].y, pts_arr[count - 1].x, pts_arr[count - 1].y);
    }
    return true;
}

bool D2DRenderContext::fill_polygon(std::vector<float2> const& pts_arr, u32 count)
{
    if (count < 2)
    {
        return false;
    }

    HRESULT hr = S_OK;

    if (m_render_target)
    {
        // Create path geometry
        ID2D1PathGeometry* geometry_ptr = nullptr;
        hr = m_factory->CreatePathGeometry(&geometry_ptr);
        if (FAILED(hr))
        {
            if (geometry_ptr)
            {
                geometry_ptr->Release();
            }
            return false;
        }

        // Write to the path geometry using the geometry sink.
        ID2D1GeometrySink* geometry_sink_ptr = nullptr;
        hr = geometry_ptr->Open(&geometry_sink_ptr);
        if (FAILED(hr))
        {
            if (geometry_sink_ptr)
            {
                geometry_sink_ptr->Release();
            }
            geometry_ptr->Release();
            return false;
        }

        if (SUCCEEDED(hr))
        {
            geometry_sink_ptr->BeginFigure(
                D2D1::Point2F(static_cast<FLOAT>(pts_arr[0].x), static_cast<FLOAT>(pts_arr[0].y)),
                D2D1_FIGURE_BEGIN_FILLED);

            for (u32 i = 0; i < count; ++i)
            {
                geometry_sink_ptr->AddLine(D2D1::Point2F(static_cast<FLOAT>(pts_arr[i].x), static_cast<FLOAT>(pts_arr[i].y)));
            }

            geometry_sink_ptr->EndFigure(D2D1_FIGURE_END_CLOSED);

            hr = geometry_sink_ptr->Close();
        }

        geometry_sink_ptr->Release();

        if (SUCCEEDED(hr))
        {
            m_render_target->FillGeometry(geometry_ptr, m_brush);
            geometry_ptr->Release();
            return true;
        }

        geometry_ptr->Release();
    }
    return false;
}

bool D2DRenderContext::fill_polygon(std::vector<POINT> const& pts_arr, u32 count)
{
    // do not fill an empty polygon
    if (count < 2)
    {
        return false;
    }

    HRESULT hr = S_OK;

    if (m_render_target)
    {
        // Create path geometry
        ID2D1PathGeometry* geometry_ptr = nullptr;
        hr = m_factory->CreatePathGeometry(&geometry_ptr);
        if (FAILED(hr))
        {
            if (geometry_ptr)
            {
                geometry_ptr->Release();
            }
            return false;
        }

        // Write to the path geometry using the geometry sink.
        ID2D1GeometrySink* geometry_sink_ptr = nullptr;
        hr = geometry_ptr->Open(&geometry_sink_ptr);
        if (FAILED(hr))
        {
            if (geometry_sink_ptr)
            {
                geometry_sink_ptr->Release();
            }
            geometry_ptr->Release();
            return false;
        }
        if (SUCCEEDED(hr))
        {
            geometry_sink_ptr->BeginFigure(
                D2D1::Point2F(static_cast<FLOAT>(pts_arr[0].x), static_cast<FLOAT>(pts_arr[0].y)),
                D2D1_FIGURE_BEGIN_FILLED);

            for (u32 i = 0; i < count; ++i)
            {
                geometry_sink_ptr->AddLine(D2D1::Point2F(static_cast<FLOAT>(pts_arr[i].x), static_cast<FLOAT>(pts_arr[i].y)));
            }

            geometry_sink_ptr->EndFigure(D2D1_FIGURE_END_CLOSED);

            hr = geometry_sink_ptr->Close();
            geometry_sink_ptr->Release();
        }
        if (SUCCEEDED(hr))
        {
            m_render_target->FillGeometry(geometry_ptr, m_brush);
            geometry_ptr->Release();
            return true;
        }

        geometry_ptr->Release();
    }
    return false;
}

bool D2DRenderContext::draw_rect(Rect rect, f32 stroke_width)
{
    if ((rect.right < rect.left) || (rect.bottom < rect.top))
    {
        return false;
    }

    DrawCmd command{};
    command.idx_buffer = {
        // Top
        0, 1, 4,
        4, 1, 5,

        // Right
        1, 6, 5,
        1, 2, 6,

        // Bottom
        3, 7, 2,
        7, 6, 2,

        // Left
        0, 4, 7,
        3, 0, 7
    };
    command.vertex_buffer = {
        SimpleVertex2D(Shaders::float2(rect.left, rect.top), Shaders::float2(0.0f, 0.0f)),
        SimpleVertex2D(Shaders::float2(rect.right, rect.top), Shaders::float2(0.0f, 0.0f)),
        SimpleVertex2D(Shaders::float2(rect.right, rect.bottom), Shaders::float2(0.0f, 0.0f)),
        SimpleVertex2D(Shaders::float2(rect.left, rect.bottom), Shaders::float2(0.0f, 0.0f)),

        SimpleVertex2D(Shaders::float2(rect.left + stroke_width, rect.top + stroke_width), Shaders::float2(0.0f, 0.0f)),
        SimpleVertex2D(Shaders::float2(rect.right - stroke_width, rect.top + stroke_width), Shaders::float2(0.0f, 0.0f)),
        SimpleVertex2D(Shaders::float2(rect.right - stroke_width, rect.bottom - stroke_width), Shaders::float2(0.0f, 0.0f)),
        SimpleVertex2D(Shaders::float2(rect.left + stroke_width, rect.bottom - stroke_width), Shaders::float2(0.0f, 0.0f)),
    };

    command.world_view_matrix = hlslpp::mul(m_world_matrix, m_view_matrix);
    command.colour = float4(m_colour.r, m_colour.g, m_colour.b, m_colour.a);

    // Transform vertices to new
    m_total_vertices += static_cast<u32>(command.vertex_buffer.size());
    m_total_indices += static_cast<u32>(command.idx_buffer.size());
    m_draw_commands.push_back(command);
    return true;
}

bool D2DRenderContext::draw_rect(float2 top_left, float2 right_bottom, f32 stroke_width)
{
    Rect rect2{ static_cast<f32>(top_left.x), static_cast<f32>(top_left.y), right_bottom.x, right_bottom.y };
    return draw_rect(rect2, stroke_width);
}

bool D2DRenderContext::draw_rect(RECT rect)
{
    Rect rect2{ static_cast<f32>(rect.left), static_cast<f32>(rect.top), static_cast<f32>(rect.right), static_cast<f32>(rect.bottom) };
    return draw_rect(rect2, 1.0f);
}

bool D2DRenderContext::draw_rect(int left, int top, int right, int bottom)
{
    Rect rect2{ static_cast<f32>(left), static_cast<f32>(top), static_cast<f32>(right), static_cast<f32>(bottom) };
    return draw_rect(rect2, 1.0f);
}

bool D2DRenderContext::fill_rect(Rect rect)
{
    if ((rect.right < rect.left) || (rect.bottom < rect.top))
    {
        return false;
    }

    DrawCmd command{};
    command.idx_buffer = {
        0, 1, 2,
        0, 2, 3
    };
    command.vertex_buffer = {
        SimpleVertex2D{ Shaders::float2({ rect.left, rect.top }), Shaders::float2({ 0.0f, 0.0f }) },
        SimpleVertex2D{ Shaders::float2({ rect.right, rect.top }), Shaders::float2({ 0.0f, 0.0f }) },
        SimpleVertex2D{ Shaders::float2({ rect.right, rect.bottom }), Shaders::float2({ 0.0f, 0.0f }) },
        SimpleVertex2D{ Shaders::float2({ rect.left, rect.bottom }), Shaders::float2({ 0.0f, 0.0f }) },
    };

    command.world_view_matrix = hlslpp::mul(m_world_matrix, m_view_matrix);
    command.colour = float4(m_colour.r, m_colour.g, m_colour.b, m_colour.a);

    // Transform vertices to new
    m_total_vertices += 4;
    m_total_indices += 6;
    m_draw_commands.push_back(command);

    return true;
}

bool D2DRenderContext::fill_rect(float2 top_left, float2 right_bottom)
{
    Rect rect2{ top_left.x, top_left.y, right_bottom.x, right_bottom.y };
    return fill_rect(rect2);
}

bool D2DRenderContext::fill_rect(RECT rect)
{
    Rect rect2{ static_cast<f32>(rect.left), static_cast<f32>(rect.top), static_cast<f32>(rect.right), static_cast<f32>(rect.bottom) };
    return fill_rect(rect2);
}

bool D2DRenderContext::fill_rect(int left, int top, int right, int bottom)
{
    Rect rect2{ static_cast<f32>(left), static_cast<f32>(top), static_cast<f32>(right), static_cast<f32>(bottom) };
    return fill_rect(rect2);
}

bool D2DRenderContext::draw_rounded_rect(Rect rect, int radius_x, int radius_y, f32 stroke_width)
{
    FAILMSG("Method not implemented.");
    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(rect.left), static_cast<FLOAT>(rect.top), static_cast<FLOAT>(rect.right), static_cast<FLOAT>(rect.bottom));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));
    if (m_render_target)
    {
        m_render_target->DrawRoundedRectangle(d2d_rounded_rect, m_brush, stroke_width);
    }
    return true;
}

bool D2DRenderContext::draw_rounded_rect(float2 top_left, float2 right_bottom, int radius_x, int radius_y, f32 stroke_width)
{
    FAILMSG("Method not implemented.");

    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(top_left.x), static_cast<FLOAT>(top_left.y), static_cast<FLOAT>(right_bottom.x), static_cast<FLOAT>(right_bottom.y));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));
    if (m_render_target)
    {
        m_render_target->DrawRoundedRectangle(d2d_rounded_rect, m_brush, static_cast<FLOAT>(stroke_width));
    }
    return true;
}

bool D2DRenderContext::draw_rounded_rect(RECT rect, int radius_x, int radius_y)
{
    FAILMSG("Method not implemented.");

    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(rect.left), static_cast<FLOAT>(rect.top), static_cast<FLOAT>(rect.right), static_cast<FLOAT>(rect.bottom));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));
    if (m_render_target)
    {
        m_render_target->DrawRoundedRectangle(d2d_rounded_rect, m_brush, 1.0f);
    }
    return true;
}

bool D2DRenderContext::draw_rounded_rect(int left, int top, int right, int bottom, int radius_x, int radius_y)
{
    FAILMSG("Method not implemented.");

    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(left), static_cast<FLOAT>(top), static_cast<FLOAT>(right), static_cast<FLOAT>(bottom));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));

    if (m_render_target)
    {
        m_render_target->DrawRoundedRectangle(d2d_rounded_rect, m_brush, 1.0f);
    }
    return true;
}

bool D2DRenderContext::fill_rounded_rect(Rect rect, int radius_x, int radius_y)
{
    FAILMSG("Method not implemented.");

    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(rect.left), static_cast<FLOAT>(rect.top), static_cast<FLOAT>(rect.right), static_cast<FLOAT>(rect.bottom));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));

    if (m_render_target)
    {
        m_render_target->FillRoundedRectangle(d2d_rounded_rect, m_brush);
    }
    return true;
}

bool D2DRenderContext::fill_rounded_rect(float2 top_left, float2 right_bottom, int radius_x, int radius_y)
{
    FAILMSG("Method not implemented.");

    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(top_left.x), static_cast<FLOAT>(top_left.y), static_cast<FLOAT>(right_bottom.x), static_cast<FLOAT>(right_bottom.y));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));

    if (m_render_target)
    {
        m_render_target->FillRoundedRectangle(d2d_rounded_rect, m_brush);
    }
    return true;
}

bool D2DRenderContext::fill_rounded_rect(RECT rect, int radius_x, int radius_y)
{
    FAILMSG("Method not implemented.");

    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(rect.left), static_cast<FLOAT>(rect.top), static_cast<FLOAT>(rect.right), static_cast<FLOAT>(rect.bottom));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));
    if (m_render_target)
    {
        m_render_target->FillRoundedRectangle(d2d_rounded_rect, m_brush);
    }
    return true;
}

bool D2DRenderContext::fill_rounded_rect(int left, int top, int right, int bottom, int radius_x, int radius_y)
{
    FAILMSG("Method not implemented.");

    D2D1_RECT_F d2d_rect = D2D1::RectF(static_cast<FLOAT>(left), static_cast<FLOAT>(top), static_cast<FLOAT>(right), static_cast<FLOAT>(bottom));
    D2D1_ROUNDED_RECT d2d_rounded_rect = D2D1::RoundedRect(d2d_rect, static_cast<FLOAT>(radius_x), static_cast<FLOAT>(radius_y));
    if (m_render_target)
    {
        m_render_target->FillRoundedRectangle(d2d_rounded_rect, m_brush);
    }
    return true;
}

bool D2DRenderContext::draw_ellipse(float2 center_pt, f64 radius_x, f64 radius_y, f32 stroke_width)
{
    constexpr u32 c_ellipse_resolution = 32;
    constexpr f32 c_two_pi = 2.0f * static_cast<f32>(M_PI);

    DrawCmd command{};
    u32 expected_idx_count = c_ellipse_resolution * 6;
    u32 expected_vtx_count = c_ellipse_resolution * 4;
    command.vertex_buffer.reserve(expected_vtx_count);
    command.idx_buffer.reserve(expected_idx_count);

    float2 center = float2(center_pt.x, center_pt.y);

    f32 step = c_two_pi / static_cast<f32>(c_ellipse_resolution);
    for (f32 dt = 0.0f; dt <= c_two_pi; dt += step)
    {
        f32 dt_a = dt - step;
        f32 dt_b = dt;
        f32 dt_c = dt + step;
        f32 dt_d = dt + step + step;

        float2 a_pt = center + float2(cos(dt_a) * static_cast<f32>(radius_x), sin(dt_a) * static_cast<f32>(radius_y));
        float2 b_pt = center + float2(cos(dt_b) * static_cast<f32>(radius_x), sin(dt_b) * static_cast<f32>(radius_y));
        float2 c_pt = center + float2(cos(dt_c) * static_cast<f32>(radius_x), sin(dt_c) * static_cast<f32>(radius_y));
        float2 d_pt = center + float2(cos(dt_d) * static_cast<f32>(radius_x), sin(dt_d) * static_cast<f32>(radius_y));

        float2 tangent_ab = hlslpp::cross(float3(a_pt - b_pt, 0.0f), float3(0.0f, 0.0f, 1.0f)).xy;
        float2 tangent_bc = hlslpp::cross(float3(b_pt - c_pt, 0.0f), float3(0.0f, 0.0f, 1.0f)).xy;
        float2 tangent_cd = hlslpp::cross(float3(c_pt - d_pt, 0.0f), float3(0.0f, 0.0f, 1.0f)).xy;

        float2 tangent_b = hlslpp::normalize(tangent_ab + tangent_bc);
        float2 tangent_c = hlslpp::normalize(tangent_bc + tangent_cd);

        // Push the plane of this line segment
        u32 start_index = static_cast<u32>(command.vertex_buffer.size());
        f32 half_stroke_width = stroke_width / 2.0f;
        command.vertex_buffer.push_back(SimpleVertex2D{ Shaders::float2(b_pt - tangent_b * half_stroke_width), Shaders::float2{} });
        command.vertex_buffer.push_back(SimpleVertex2D{ Shaders::float2(c_pt - tangent_c * half_stroke_width), Shaders::float2{} });
        command.vertex_buffer.push_back(SimpleVertex2D{ Shaders::float2(c_pt + tangent_c * half_stroke_width), Shaders::float2{} });
        command.vertex_buffer.push_back(SimpleVertex2D{ Shaders::float2(b_pt + tangent_b * half_stroke_width), Shaders::float2{} });

        // Push the indices of this line segment
        command.idx_buffer.push_back(start_index);
        command.idx_buffer.push_back(start_index + 1);
        command.idx_buffer.push_back(start_index + 2);
        command.idx_buffer.push_back(start_index);
        command.idx_buffer.push_back(start_index + 2);
        command.idx_buffer.push_back(start_index + 3);
    }

    command.world_view_matrix = hlslpp::mul(m_world_matrix, m_view_matrix);
    command.colour = float4(m_colour.r, m_colour.g, m_colour.b, m_colour.a);

    // Transform vertices to new
    m_total_vertices += static_cast<u32>(command.vertex_buffer.size());
    m_total_indices += static_cast<u32>(command.idx_buffer.size());
    m_draw_commands.push_back(command);

    return true;
}

bool D2DRenderContext::draw_ellipse(int center_x, int center_y, int radius_x, int radius_y)
{
    draw_ellipse(float2(static_cast<f32>(center_x), static_cast<f32>(center_y)), radius_x, radius_y);
    return true;
}

bool D2DRenderContext::fill_ellipse(float2 center_pt, f64 radius_x, f64 radius_y)
{
    constexpr u32 c_ellipse_resolution = 32;
    constexpr f32 c_two_pi = 2.0f * static_cast<f32>(M_PI);

    DrawCmd command{};
    u32 expected_idx_count = c_ellipse_resolution * 6;
    u32 expected_vtx_count = c_ellipse_resolution * 4;
    command.vertex_buffer.reserve(expected_vtx_count);
    command.idx_buffer.reserve(expected_idx_count);

    float2 center = float2(center_pt.x, center_pt.y);

    f32 step = c_two_pi / static_cast<f32>(c_ellipse_resolution);

    // Add the center vertex
    command.vertex_buffer.push_back(SimpleVertex2D{ Shaders::float2(center), Shaders::float2{} });

    // Populate all the vertices
    u32 n_points = c_ellipse_resolution;
    for (f32 dt = 0.0f; dt <= c_two_pi; dt += step)
    {
        f32 dt_a = dt;
        float2 start_pt = center + float2(cos(dt_a) * static_cast<f32>(radius_x), sin(dt_a) * static_cast<f32>(radius_y));
        command.vertex_buffer.push_back(SimpleVertex2D{ Shaders::float2(start_pt), Shaders::float2{} });
    }

    // Add the indices
    for (u32 i = 0; i < n_points; ++i)
    {
        command.idx_buffer.push_back(0);
        command.idx_buffer.push_back(i);
        command.idx_buffer.push_back(std::max<u32>((i + 1) % n_points, 1));
    }

    command.world_view_matrix = hlslpp::mul(m_world_matrix, m_view_matrix);
    command.colour = float4(m_colour.r, m_colour.g, m_colour.b, m_colour.a);

    // Transform vertices to new
    m_total_vertices += static_cast<u32>(command.vertex_buffer.size());
    m_total_indices += static_cast<u32>(command.idx_buffer.size());
    m_draw_commands.push_back(command);

    return true;
}

bool D2DRenderContext::fill_ellipse(int center_x, int center_y, int radius_x, int radius_y)
{
    fill_ellipse(float2(static_cast<f32>(center_x), static_cast<f32>(center_y)), radius_x, radius_y);
    return true;
}

bool D2DRenderContext::draw_string(std::string const& text, float2 top_left, f64 right, f64 bottom)
{
    FAILMSG("Method not implemented.");

    if (m_render_target)
    {
        D2D1_DRAW_TEXT_OPTIONS options = D2D1_DRAW_TEXT_OPTIONS_CLIP;
        if (right == -1.0 || bottom == -1.0) // ignore the right and bottom edge to enable drawing in entire Level
        {
            options = D2D1_DRAW_TEXT_OPTIONS_NONE;
            right = bottom = FLT_MAX;
        }
        D2D1_RECT_F layout_rect = D2D1::RectF(static_cast<FLOAT>(top_left.x), static_cast<FLOAT>(top_left.y), static_cast<FLOAT>(right), static_cast<FLOAT>(bottom));

        std::wstring w_text(text.begin(), text.end());
        m_render_target->DrawText(w_text.c_str(), static_cast<UINT32>(w_text.length()), m_font->get_text_format(), layout_rect, m_brush, options);
    }

    return true;
}

bool D2DRenderContext::draw_string(std::string const& text_ref, RECT bounding_rect)
{
    return draw_string(text_ref, bounding_rect.left, bounding_rect.top, bounding_rect.right, bounding_rect.bottom);
}

bool D2DRenderContext::draw_string(std::string const& text_ref, Rect bounding_rect)
{
    return draw_string(text_ref, static_cast<int>(bounding_rect.left), static_cast<int>(bounding_rect.top), static_cast<int>(bounding_rect.right), static_cast<int>(bounding_rect.bottom));
}

bool D2DRenderContext::draw_string(std::string const& text_ref, int x_pos, int y_pos, int right, int bottom)
{
    return draw_string(text_ref, float2(static_cast<f32>(x_pos), static_cast<f32>(y_pos)), right, bottom);
}

bool D2DRenderContext::draw_bitmap(Bitmap* image_ptr, float2 position, Rect src_rect)
{
    if (image_ptr == nullptr)
    {
        return false;
    }
    f32 width = static_cast<f32>(image_ptr->get_width());
    f32 height = static_cast<f32>(image_ptr->get_height());
    // The size and position, in device-independent pixels in the bitmap's coordinate space, of the area within the bitmap to draw.
    D2D1_RECT_F src_rect_f;
    src_rect_f.left = static_cast<FLOAT>(src_rect.left) / width;
    src_rect_f.right = static_cast<FLOAT>(src_rect.right) / width;
    src_rect_f.top = static_cast<FLOAT>(src_rect.top) / height;
    src_rect_f.bottom = static_cast<FLOAT>(src_rect.bottom) / height;

    // http://msdn.microsoft.com/en-us/library/dd371880(v=VS.85).aspx
    // The size and position, in device-independent pixels in the render target's coordinate space,
    // of the area to which the bitmap is drawn. If the rectangle is not well-ordered, nothing is drawn,
    // but the render target does not enter an error state.
    D2D1_RECT_F dst_rect_f;
    dst_rect_f.left = static_cast<FLOAT>(position.x);
    dst_rect_f.right = dst_rect_f.left + static_cast<FLOAT>(src_rect.right - src_rect.left);
    dst_rect_f.top = static_cast<FLOAT>(position.y);
    dst_rect_f.bottom = dst_rect_f.top + static_cast<FLOAT>(src_rect.bottom - src_rect.top);

    DrawCmd command{};
    command.idx_buffer = {
        0, 1, 2,
        0, 2, 3
    };
    command.vertex_buffer = {
        SimpleVertex2D{ Shaders::float2({ dst_rect_f.left, dst_rect_f.top }), Shaders::float2({ src_rect_f.left, src_rect_f.top }) },
        SimpleVertex2D{ Shaders::float2({ dst_rect_f.right, dst_rect_f.top }), Shaders::float2({ src_rect_f.right, src_rect_f.top }) },
        SimpleVertex2D{ Shaders::float2({ dst_rect_f.right, dst_rect_f.bottom }), Shaders::float2({ src_rect_f.right, src_rect_f.bottom }) },
        SimpleVertex2D{ Shaders::float2({ dst_rect_f.left, dst_rect_f.bottom }), Shaders::float2({ src_rect_f.left, src_rect_f.bottom }) },
    };

    command.world_view_matrix = hlslpp::mul(m_world_matrix, m_view_matrix);
    command.colour = float4(1.0f, 1.0f, 1.0f, 1.0f);
    command.texture_srv = image_ptr->get_srv();

    // Transform vertices to new
    m_total_vertices += 4;
    m_total_indices += 6;
    m_draw_commands.push_back(command);
    return true;
}

bool D2DRenderContext::draw_bitmap(Bitmap* image_ptr, float2 position)
{
    assert(image_ptr);

    Rect src_rect2{ 0.0f, 0.0f, static_cast<f32>(image_ptr->get_width()), static_cast<f32>(image_ptr->get_height()) };
    return draw_bitmap(image_ptr, position, src_rect2);
}

bool D2DRenderContext::draw_bitmap(Bitmap* image_ptr, int x, int y, RECT src_rect)
{
    Rect src_rect2{ static_cast<f32>(src_rect.left), static_cast<f32>(src_rect.top), static_cast<f32>(src_rect.right), static_cast<f32>(src_rect.bottom) };
    return draw_bitmap(image_ptr, float2(static_cast<f32>(x), static_cast<f32>(y)), src_rect2);
}

bool D2DRenderContext::draw_bitmap(Bitmap* image_ptr, int x, int y)
{
    assert(image_ptr);

    Rect src_rect2{ 0.0f, 0.0f, static_cast<f32>(image_ptr->get_width()), static_cast<f32>(image_ptr->get_height()) };
    return draw_bitmap(image_ptr, float2(static_cast<f32>(x), static_cast<f32>(y)), src_rect2);
}

bool D2DRenderContext::draw_bitmap(Bitmap* image_ptr, RECT src_rect)
{
    Rect src_rect2{ static_cast<f32>(src_rect.left), static_cast<f32>(src_rect.top), static_cast<f32>(src_rect.right), static_cast<f32>(src_rect.bottom) };
    return draw_bitmap(image_ptr, float2(0.0f, 0.0f), src_rect2);
}

bool D2DRenderContext::draw_bitmap(Bitmap* image_ptr)
{
    assert(image_ptr);

    Rect src_rect2{ 0.0f, 0.0f, static_cast<f32>(image_ptr->get_width()), static_cast<f32>(image_ptr->get_height()) };
    return draw_bitmap(image_ptr, float2(0.0f, 0.0f), src_rect2);
}

void D2DRenderContext::set_color(u32 color)
{
    u8 a = color & 0xff;
    m_colour = D2D1::ColorF(color >> 8, a / 255.0f);

    if (m_brush)
    {
        m_brush->SetColor(m_colour);
    }
}

u32 D2DRenderContext::get_color() const
{
    D2D1_COLOR_F d_color = m_brush->GetColor();
    return MK_COLOR(static_cast<unsigned char>(d_color.r * 255), static_cast<unsigned char>(d_color.g * 255), static_cast<unsigned char>(d_color.b * 255), static_cast<unsigned char>(d_color.a * 255));
}

void D2DRenderContext::set_world_matrix(float4x4 const& mat)
{
    m_world_matrix = mat;
    update_transforms();
}

float4x4 D2DRenderContext::get_world_matrix() const
{
    return m_world_matrix;
}

void D2DRenderContext::set_view_matrix(float4x4 const& mat)
{
    m_view_matrix = mat;
    update_transforms();
}

float4x4 D2DRenderContext::get_view_matrix() const
{
    return m_view_matrix;
}

void D2DRenderContext::set_bitmap_interpolation_mode(BitmapInterpolationMode mode)
{
    switch (mode)
    {
        case BitmapInterpolationMode::Linear:
            m_interpolation_mode = D2D1_BITMAP_INTERPOLATION_MODE_LINEAR;
            break;
        case BitmapInterpolationMode::NearestNeighbor:
            m_interpolation_mode = D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
            break;
        default:
            assert("Case not supported");
            break;
    }
}

void D2DRenderContext::update_transforms()
{
    float4x4 result = hlslpp::mul(m_world_matrix, m_view_matrix);
    auto r = D2D1::Matrix3x2F(result._11, result._12, result._21, result._22, result._41, result._42);
    if (m_render_target)
    {
        m_render_target->SetTransform(r);
    }
}

} // namespace Graphics
#endif
