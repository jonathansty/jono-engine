#pragma once

#include "core/MathTypes.h"

class RenderWorld;

class FreeCam
{
public:
    FreeCam(std::shared_ptr<RenderWorld> const& world);

    ~FreeCam();

    void tick(double delta_time);

private:
    std::shared_ptr<RenderWorld> m_world;

    float3 m_position;

    f32 m_x_rotation;
    f32 m_y_rotation;
    quaternion m_rotation;
};
