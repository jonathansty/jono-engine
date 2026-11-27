#pragma once
#if FEATURE_D2D

#include "AbstractGame.h"
#include "framework/World.h"

using framework::EntityHandle;
using framework::World;

class GameTest2D final : public AbstractGame
{
public:
    GameTest2D() = default;
    ~GameTest2D() override = default;

    void ConfigureEngine(EngineCfg& engine_settings) override;
    void ConfigureGame(GameCfg& game_settings) override {}

    void OnStartup() override;

    void OnShutdown() override;

    void OnPaint2D(Graphics::D2DRenderContext& ctx) override;

    void OnUpdate(double delta_time) override;

private:
    struct DrawElement
    {
        float4x4 matrix;
        std::unique_ptr<Bitmap> bmp;
    };
    std::vector<DrawElement> m_bitmaps;
};

#endif
