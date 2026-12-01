#pragma once

#if FEATURE_D2D
#include "core/MathTypes.h"
#include <box2d/b2_draw.h>
namespace Graphics
{
class D2DRenderContext;
}

class Box2DDebugRenderer final : public b2Draw
{
public:
    Box2DDebugRenderer();
    ~Box2DDebugRenderer() override;

    // C++11 make the class non-copyable
    Box2DDebugRenderer(Box2DDebugRenderer const&) = delete;
    Box2DDebugRenderer& operator=(Box2DDebugRenderer const&) = delete;

    // Draw a closed polygon provided in CCW order.
    void DrawPolygon(b2Vec2 const* vertices, int32 vertex_count, b2Color const& color) override;

    // Draw a solid closed polygon provided in CCW order.
    void DrawSolidPolygon(b2Vec2 const* vertices, int32 vertex_count, b2Color const& color) override;

    // Draw a circle.
    void DrawCircle(b2Vec2 const& center, float radius, b2Color const& color) override;

    // Draw a solid circle.
    void DrawSolidCircle(b2Vec2 const& center, float radius, b2Vec2 const& axis, b2Color const& color) override;

    // Draw a line segment.
    void DrawSegment(b2Vec2 const& p1, b2Vec2 const& p2, b2Color const& color) override;

    // Draw a transform. Choose your own length scale.
    void DrawTransform(b2Transform const& xf) override;

    void DrawPoint(b2Vec2 const& pos, float size, b2Color const& color) override;

    void set_draw_ctx(class Graphics::D2DRenderContext* context);

private:
    class Graphics::D2DRenderContext* m_context = nullptr;
    u32 m_color = 0;
    float4x4 m_mat_scale = float4x4::identity();
};
#endif
