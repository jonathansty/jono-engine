#pragma once

#include "core/MathTypes.h"

class RenderWorld;
class RenderWorldCamera;

class OrbitCamera
{
public:
    OrbitCamera(std::shared_ptr<RenderWorld> const& world);

    ~OrbitCamera();

    void tick(double delta_time);

private:
    std::shared_ptr<RenderWorld> m_world;

    float3 m_center;
    float m_zoom;
    float m_timer;
    float m_up_timer;
};
