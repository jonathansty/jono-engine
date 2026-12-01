#include "SceneViewer.pch.h"

#if FEATURE_D2D
#include "GameTest2D.h"

#include "Engine/GameEngine.h"
#include "Components.h"
#include "Overlays.h"

void GameTest2D::configure_engine(EngineCfg& engine_settings)
{
    engine_settings.use_d2d = true;
    engine_settings.use_d2d_aa = true;
}

void GameTest2D::on_startup()
{
    m_bitmaps.reserve(100);
    m_bitmaps.push_back({ float4x4::identity(), Bitmap::load("Tests/Bitmaps/coinBronze.png") });
    m_bitmaps.push_back({ float4x4::identity(), Bitmap::load("Tests/Bitmaps/coinSilver.png") });
    m_bitmaps.push_back({ float4x4::identity(), Bitmap::load("Tests/Bitmaps/coinGold.png") });
    m_bitmaps.push_back({ float4x4::identity(), Bitmap::load("Tests/Bitmaps/character.png") });

    float width_offset = 0;
    float height_offset = 0;
    float row_height = 0;
    for (u32 i = 0; i < m_bitmaps.size(); ++i)
    {
        auto const& bmp = m_bitmaps[i].bmp;
        float4x4 c = float4x4::translation({ width_offset, height_offset, 0.0f });

        float new_width_offset = width_offset + bmp->get_width();
        if (new_width_offset > 200)
        {
            height_offset += row_height;
            row_height = 0;
            width_offset = 0;

            c = float4x4::translation({ width_offset, height_offset, 0.0f });
        }

        m_bitmaps[i].matrix = c;

        width_offset = new_width_offset;
        row_height = std::max<float>(row_height, static_cast<float>(bmp->get_height()));
    }
}

void GameTest2D::on_shutdown()
{
}

void GameTest2D::on_paint_2d(Graphics::D2DRenderContext& ctx)
{
    ctx.draw_background(MK_COLOR(153, 217, 234, 255));

    std::for_each(m_bitmaps.begin(), m_bitmaps.end(), [&ctx](auto const& el)
        {
		ctx.set_world_matrix(el.matrix);
		ctx.draw_bitmap(el.bmp.get()); });
}

void GameTest2D::on_update(f64 delta_time)
{
}
#endif
