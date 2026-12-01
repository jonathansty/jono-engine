#pragma once

#if FEATURE_D2D

#include <d2d1.h>
#include <d2d1helper.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

#include "Graphics.h"
#include "ConstantBuffer.h"
#include "ShaderTypes.h"

struct ID2D1Factory;
struct ID2D1RenderTarget;
struct ID2D1SolidColorBrush;
class Font;
class Bitmap;
class GraphicsThread;

namespace Graphics
{
class Renderer;
class Shader;
using ShaderRef = std::shared_ptr<Shader>;
}

using hlslpp::float2;

namespace Graphics
{

// Bitmap interpolation mode enum
enum class BitmapInterpolationMode
{
    Linear,
    NearestNeighbor
};

struct SimpleVertex2D
{
    Shaders::float2 pos;
    Shaders::float2 uv;
};

struct DrawCmd
{
    enum class Command
    {
        Mesh,
        Clear
    };

    Command type = Command::Mesh;

    std::vector<u32> idx_buffer;
    std::vector<SimpleVertex2D> vertex_buffer;

    u32 idx_offset = 0;
    u32 vertex_offset = 0;

    float4 colour;
    float4x4 world_view_matrix;

    GraphicsResourceHandle texture_srv = GraphicsResourceHandle::invalid();

    static constexpr u8 c_draw_cmd_size = 48;
    u8 data[c_draw_cmd_size]{};
};

// Lightweight 2D render context that can be used to draw to a D2D target.
class ENGINE_API D2DRenderContext final
{
public:
    D2DRenderContext(Renderer* renderer, ID2D1Factory* factory, ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush, Font* font);
    D2DRenderContext();

    D2DRenderContext(D2DRenderContext const&) = delete;
    D2DRenderContext& operator=(D2DRenderContext const&) = delete;
    ~D2DRenderContext() = default;

    bool begin_paint(Renderer* renderer, ID2D1Factory* factory, ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush, Font* font);
    bool end_paint();

    bool draw_background(u32 background_color);
    //! Draws a line from p1 to p2 using the stroke_width
    bool draw_line(float2 p1, float2 p2, f32 stroke_width = 1.0f);
    //! Draws a line from the coordinate defined by x1 and y1 to the coordinate defined by x2 and y2
    bool draw_line(int x1, int y1, int x2, int y2);

    //! Draws a polygon defined by the coordinates in pts_arr
    //! count is the number of points that must be drawn
    //! If close is true then it will connect the start and end coordinate
    bool draw_polygon(std::vector<float2> const& pts_arr, u32 count, bool close = true, f64 stroke_width = 1.0);

    //! Draws a polygon defined by the coordinates in pts_arr
    //! count is the number of points that must be drawn
    //! If close is true then it will connect the start and end coordinate
    bool draw_polygon(std::vector<POINT> const& pts_arr, u32 count, bool close = true);

    //! Fills the interior of a polygon defined by the coordinates in pts_arr
    //! count is the number of points that must be drawn
    bool fill_polygon(std::vector<float2> const& pts_arr, u32 count);

    //! Fills the interior of a polygon defined by the coordinates in pts_arr
    //! count is the number of points that must be drawn
    bool fill_polygon(std::vector<POINT> const& pts_arr, u32 count);

    using Rect = D2D1_RECT_F;

    bool draw_rect(Rect rect, f32 stroke_width = 1.0f);
    bool draw_rect(float2 top_left, float2 right_bottom, f32 stroke_width = 1.0f);
    bool draw_rect(RECT rect);
    bool draw_rect(int left, int top, int right, int bottom);

    bool fill_rect(Rect rect);
    bool fill_rect(float2 top_left, float2 right_bottom);
    bool fill_rect(RECT rect);
    bool fill_rect(int left, int top, int right, int bottom);

    bool draw_rounded_rect(Rect rect, int radius_x, int radius_y, f32 stroke_width = 1.0f);
    bool draw_rounded_rect(float2 top_left, float2 right_bottom, int radius_x, int radius_y, f32 stroke_width = 1.0f);
    bool draw_rounded_rect(RECT rect, int radius_x, int radius_y);
    bool draw_rounded_rect(int left, int top, int right, int bottom, int radius_x, int radius_y);

    bool fill_rounded_rect(Rect rect, int radius_x, int radius_y);
    bool fill_rounded_rect(float2 top_left, float2 right_bottom, int radius_x, int radius_y);
    bool fill_rounded_rect(RECT rect, int radius_x, int radius_y);
    bool fill_rounded_rect(int left, int top, int right, int bottom, int radius_x, int radius_y);

    bool draw_ellipse(float2 center_pt, f64 radius_x, f64 radius_y, f32 stroke_width = 1.0f);
    bool draw_ellipse(int center_x, int center_y, int radius_x, int radius_y);

    //! Paints the interior of the specified ellipse using the specified position and radius
    bool fill_ellipse(float2 center_pt, f64 radius_x, f64 radius_y);

    //! Paints the interior of the specified ellipse using the specified position and radius
    bool fill_ellipse(int center_x, int center_y, int radius_x, int radius_y);

    //! Draws text in the specified rectangle
    bool draw_string(std::string const& text_ref, RECT bounding_rect);

    //! Draws text in the specified rectangle
    bool draw_string(std::string const& text_ref, Rect bounding_rect);

    //! Draws text in the specified rectangle; the top-left corner of the rectangle is defined by top_left
    //! The params right and bottom are optional, if left out they are set to the max value of a float type
    bool draw_string(std::string const& text_ref, float2 top_left, f64 right = -1.0, f64 bottom = -1.0);

    //! Draws text in the specified rectangle; the top-left corner of the rectangle is defined by x_pos and y_pos
    //! The params right and bottom are optional, if left out they are set to the max value of a float type
    bool draw_string(std::string const& text_ref, int x_pos, int y_pos, int right = -1, int bottom = -1);

    //! Draws an image on the position
    //! src_rect: defines the cliprect on the source image. Allows to draw a part of an image
    bool draw_bitmap(Bitmap* image_ptr, float2 position, Rect src_rect);

    //! Draws an image on the position
    bool draw_bitmap(Bitmap* image_ptr, float2 position);

    //! Draws an image on the position defined by x and y
    //! src_rect: defines the cliprect on the source image. Allows to draw a part of an image
    bool draw_bitmap(Bitmap* image_ptr, int x, int y, RECT src_rect);

    //! Draws an image on the position defined by x and y
    bool draw_bitmap(Bitmap* image_ptr, int x, int y);

    //! Draws an image on position x:0, and y:0. Assuming that matrices are used to define the position.
    //! src_rect: defines the cliprect on the source image. Allows to draw a part of an image
    bool draw_bitmap(Bitmap* image_ptr, RECT src_rect);

    //! Draws an image on position x:0, and y:0. Assuming that matrices are used to define the position.
    bool draw_bitmap(Bitmap* image_ptr);

    void set_color(u32 color);
    u32 get_color() const;

    void set_world_matrix(hlslpp::float4x4 const& mat);
    hlslpp::float4x4 get_world_matrix() const;

    void set_view_matrix(hlslpp::float4x4 const& mat);
    hlslpp::float4x4 get_view_matrix() const;

    void set_bitmap_interpolation_mode(BitmapInterpolationMode mode);

    void set_default_font() { m_font = m_default_font; }
    void set_font(Font* font)
    {
        m_font = font;
        if (!m_font)
        {
            m_font = m_default_font;
        }
    }
    Font* get_font() const { return m_font; }

    std::vector<DrawCmd> get_commands() const { return m_draw_commands; }

private:
    void update_transforms();

    Renderer* m_renderer = nullptr;
    ID2D1Factory* m_factory = nullptr;
    ID2D1RenderTarget* m_render_target = nullptr;
    Font* m_default_font = nullptr;

    // Currently in-use brush (non-owning)
    ID2D1SolidColorBrush* m_brush = nullptr;
    D2D1::ColorF m_colour{ 1.0f, 1.0f, 1.0f, 1.0f };

    // Currently in-use font (non-owning)
    Font* m_font = nullptr;

    D2D1_BITMAP_INTERPOLATION_MODE m_interpolation_mode = D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR;

    hlslpp::float4x4 m_world_matrix;
    hlslpp::float4x4 m_view_matrix;

    std::vector<DrawCmd> m_draw_commands;

    u32 m_total_vertices = 0;
    u32 m_total_indices = 0;

    u32 m_current_vertices = 0;
    u32 m_current_indices = 0;
    ComPtr<ID3D11Buffer> m_vertex_buffer;
    ComPtr<ID3D11Buffer> m_index_buffer;
    ComPtr<ID3D11InputLayout> m_input_layout;

    ConstantBufferRef m_global_cb;
    ShaderRef m_vertex_shader;
    ShaderRef m_pixel_shader;

    hlslpp::float4x4 m_projection_matrix;

    friend GraphicsThread;
};

} // namespace Graphics
#endif
