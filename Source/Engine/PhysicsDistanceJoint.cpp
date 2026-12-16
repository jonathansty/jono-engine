#include "engine.pch.h"
#include "GameEngine.h"

#include "PhysicsDistanceJoint.h"
#include "PhysicsActor.h"

PhysicsDistanceJoint::PhysicsDistanceJoint(PhysicsActor* act_a, float2 anchor_a, PhysicsActor* act_b, float2 anchor_b, double length, double damping_ratio)
{
    b2DistanceJointDef distance_joint_def;
    distance_joint_def.bodyA = act_a->m_body;
    distance_joint_def.bodyB = act_b->m_body;
    distance_joint_def.localAnchorA = b2Vec2((float)anchor_a.x / (float)PhysicsActor::c_scale, (float)anchor_a.y / (float)PhysicsActor::c_scale);
    distance_joint_def.localAnchorB = b2Vec2((float)anchor_b.x / (float)PhysicsActor::c_scale, (float)anchor_b.y / (float)PhysicsActor::c_scale);
    distance_joint_def.length = (float)length / (float)PhysicsActor::c_scale;

    // #TODO: Add stiffness
    distance_joint_def.damping = (float)damping_ratio;

    m_distance_joint = reinterpret_cast<b2DistanceJoint*>((GameEngine::instance())->get_box2d_world()->CreateJoint(&distance_joint_def));
}

PhysicsDistanceJoint::~PhysicsDistanceJoint()
{
    (GameEngine::instance())->get_box2d_world()->DestroyJoint(m_distance_joint);
}

double PhysicsDistanceJoint::get_length() const
{
    return m_distance_joint->GetLength() * (float)PhysicsActor::c_scale;
}

void PhysicsDistanceJoint::set_length(double length)
{
    if (length < 0.1)
    {
        FAILMSG("Length can not be a very small number ");
    }
    m_distance_joint->SetLength((float)length / (float)PhysicsActor::c_scale);
}

double PhysicsDistanceJoint::get_damping_ratio() const
{
    return m_distance_joint->GetDamping();
}

void PhysicsDistanceJoint::set_damping_ratio(double damping_ratio)
{
    m_distance_joint->SetDamping((float)damping_ratio);
}

float2 PhysicsDistanceJoint::get_reaction_force(double delta_time) const
{
    b2Vec2 vec2 = m_distance_joint->GetReactionForce(1 / (float)delta_time);
    return float2(vec2.x, vec2.y);
}

double PhysicsDistanceJoint::get_reaction_torque(double delta_time) const
{
    return m_distance_joint->GetReactionTorque(1 / (float)delta_time);
}
