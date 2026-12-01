#pragma once
#if FEATURE_D2D

#include "AbstractGame.h"
#include "framework/World.h"

using Framework::EntityHandle;
using Framework::World;

class GameTest2D final : public AbstractGame
{
public:
    GameTest2D() = default;
    ~GameTest2D() override = default;

    void configure_engine(EngineCfg& engine_settings) override;
    void configure_game(GameCfg& game_settings) override {}

    void on_startup() override;

    void on_shutdown() override;

    void on_paint_2d(Graphics::D2DRenderContext& ctx) override;

    void on_update(f64 delta_time) override;

private:
    struct DrawElement
    {
        float4x4 matrix;
        std::unique_ptr<Bitmap> bmp;
    };
    std::vector<DrawElement> m_bitmaps;
};

#endif
