#include "engine.pch.h"
#include "GameEngine.h"

#include "PhysicsDistanceJoint.h"
#include "PhysicsActor.h"

PhysicsDistanceJoint::PhysicsDistanceJoint(PhysicsActor* act_a_ptr, float2 anchor_a, PhysicsActor* act_b_ptr, float2 anchor_b, double length, double damping_ratio)
{
    b2DistanceJointDef distance_joint_def;
    distance_joint_def.bodyA = act_a_ptr->m_body_ptr;
    distance_joint_def.bodyB = act_b_ptr->m_body_ptr;
    distance_joint_def.localAnchorA = b2Vec2((float)anchor_a.x / (float)PhysicsActor::c_scale, (float)anchor_a.y / (float)PhysicsActor::c_scale);
    distance_joint_def.localAnchorB = b2Vec2((float)anchor_b.x / (float)PhysicsActor::c_scale, (float)anchor_b.y / (float)PhysicsActor::c_scale);
    distance_joint_def.length = (float)length / (float)PhysicsActor::c_scale;

    // #TODO: Add stiffness
    distance_joint_def.damping = (float)damping_ratio;

    m_distance_joint_ptr = reinterpret_cast<b2DistanceJoint*>((GameEngine::instance())->get_box2d_world()->CreateJoint(&distance_joint_def));
}

PhysicsDistanceJoint::~PhysicsDistanceJoint()
{
    (GameEngine::instance())->get_box2d_world()->DestroyJoint(m_distance_joint_ptr);
}

double PhysicsDistanceJoint::GetLength() const
{
    return m_distance_joint_ptr->GetLength() * (float)PhysicsActor::c_scale;
}

void PhysicsDistanceJoint::SetLength(double length)
{
    if (length < 0.1)
    {
        FAILMSG("Length can not be a very small number ");
    }
    m_distance_joint_ptr->SetLength((float)length / (float)PhysicsActor::c_scale);
}

double PhysicsDistanceJoint::GetDampingRatio() const
{
    return m_distance_joint_ptr->GetDamping();
}

void PhysicsDistanceJoint::SetDampingRatio(double damping_ratio)
{
    m_distance_joint_ptr->SetDamping((float)damping_ratio);
}

float2 PhysicsDistanceJoint::GetReactionForce(double delta_time) const
{
    b2Vec2 vec2 = m_distance_joint_ptr->GetReactionForce(1 / (float)delta_time);
    return float2(vec2.x, vec2.y);
}

double PhysicsDistanceJoint::GetReactionTorque(double delta_time) const
{
    return m_distance_joint_ptr->GetReactionTorque(1 / (float)delta_time);
}
