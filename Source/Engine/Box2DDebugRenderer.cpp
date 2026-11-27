#include "engine.pch.h"
#if FEATURE_D2D
#include "Box2DDebugRenderer.h"

#include "PhysicsActor.h"
#include "graphics/2DRenderContext.h"

Box2DDebugRenderer::Box2DDebugRenderer()
{
    m_color = MK_COLOR(255, 255, 255, 187);
    m_mat_scale = float4x4::scale((float)PhysicsActor::c_scale);
}

Box2DDebugRenderer::~Box2DDebugRenderer()
{
}

/// Draw a closed polygon provided in CCW order.
void Box2DDebugRenderer::DrawPolygon(b2Vec2 const* vertices, int32 vertex_count, b2Color const& color)
{
    std::vector<float2> vertexs_arr;
    for (int i = 0; i < vertex_count; i++)
    {
        vertexs_arr.push_back(float2(vertices[i].x, vertices[i].y));
    }
    m_context->set_world_matrix(m_mat_scale);
    m_context->set_color(MK_COLOR((byte)color.r, (byte)color.g, (byte)color.b, (m_color & 0xFF)));
    m_context->draw_polygon(vertexs_arr, vertex_count, true, 1.0f / (float)PhysicsActor::c_scale);
}

//------------------------------------------------------------------------------
// Box2DDebugRenderer class definitions. Encapsulated the user defined game settings
//------------------------------------------------------------------------------
/// Draw a solid closed polygon provided in CCW order.
void Box2DDebugRenderer::DrawSolidPolygon(b2Vec2 const* vertices, int32 vertex_count, b2Color const& color)
{
    UNREFERENCED_PARAMETER(color);
    std::vector<float2> vertexs_arr;
    for (int i = 0; i < vertex_count; i++)
    {
        vertexs_arr.push_back(float2(vertices[i].x, vertices[i].y));
    }
    m_context->set_world_matrix(m_mat_scale);
    m_context->set_color(m_color);
    m_context->fill_polygon(vertexs_arr, vertex_count);
}

/// Draw a circle.
void Box2DDebugRenderer::DrawCircle(b2Vec2 const& center, float radius, b2Color const& color)
{
    UNREFERENCED_PARAMETER(color);

    m_context->set_world_matrix(m_mat_scale);
    m_context->set_color(m_color);
    m_context->draw_ellipse(float2(center.x, center.y), radius, radius, (double)1.0 / (double)PhysicsActor::c_scale);
}

/// Draw a solid circle.
void Box2DDebugRenderer::DrawSolidCircle(b2Vec2 const& center, float radius, b2Vec2 const& axis, b2Color const& color)
{
    UNREFERENCED_PARAMETER(color);
    UNREFERENCED_PARAMETER(axis);

    m_context->set_world_matrix(m_mat_scale);
    m_context->set_color(m_color);
    m_context->fill_ellipse(float2(center.x, center.y), radius, radius);
}

/// Draw a line segment.
void Box2DDebugRenderer::DrawSegment(b2Vec2 const& p1, b2Vec2 const& p2, b2Color const& color)
{
    UNREFERENCED_PARAMETER(color);

    m_context->set_world_matrix(m_mat_scale);
    m_context->set_color(m_color);
    m_context->draw_line(float2(p1.x, p1.y), float2(p2.x, p2.y), (double)1.0 / (double)PhysicsActor::c_scale);
}

/// Draw a transform. Choose your own length scale.
/// @param xf a transform.
void Box2DDebugRenderer::DrawTransform(b2Transform const& xf)
{
    m_context->set_world_matrix(m_mat_scale);
    m_context->set_color(m_color);
    // the position
    m_context->set_color(MK_COLOR(0, 0, 0, 255));
    m_context->draw_ellipse(float2(xf.p.x, xf.p.y), (double)2.0 / (double)PhysicsActor::c_scale, (double)2.0 / (double)PhysicsActor::c_scale, (double)1.0 / (double)PhysicsActor::c_scale);
    // the x axis
    float2 x(xf.q.GetXAxis().x, xf.q.GetXAxis().y);
    x = x / (float)PhysicsActor::c_scale * 20.0f;
    m_context->set_color(MK_COLOR(255, 0, 187, 255));
    m_context->draw_line(float2(xf.p.x, xf.p.y), float2(xf.p.x, xf.p.y) + x, (double)1.0 / (double)PhysicsActor::c_scale);

    // the y axis
    float2 y(xf.q.GetYAxis().x, xf.q.GetYAxis().y);
    y = y / (float)PhysicsActor::c_scale * 20.0f;
    m_context->set_color(MK_COLOR(0, 255, 187, 255));
    m_context->draw_line(float2(xf.p.x, xf.p.y), float2(xf.p.x, xf.p.y) + y, (double)1.0 / (double)PhysicsActor::c_scale);
}

void Box2DDebugRenderer::DrawPoint(b2Vec2 const& pos, float size, b2Color const& color)
{
    UNREFERENCED_PARAMETER(color);
    assert(m_context);

    m_context->set_world_matrix(m_mat_scale);
    float x = pos.x;
    float y = pos.y;

    m_context->set_color(m_color);
    m_context->draw_ellipse(float2(x, y), size / (2.0f * (float)PhysicsActor::c_scale), size / (2.0f * (float)PhysicsActor::c_scale));
}

void Box2DDebugRenderer::set_draw_ctx(class Graphics::D2DRenderContext* context)
{
    m_context = context;
}
#endif
