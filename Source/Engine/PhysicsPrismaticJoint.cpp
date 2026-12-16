#include "engine.pch.h"

#include "GameEngine.h"

#include "PhysicsPrismaticJoint.h"
#include "PhysicsActor.h"

PhysicsPrismaticJoint::PhysicsPrismaticJoint(PhysicsActor* act_a, float2 anchor_a, PhysicsActor* act_b, float2 anchor_b, float2 joint_axis, bool collide)
{
    b2PrismaticJointDef prismatic_joint_def;
    prismatic_joint_def.bodyA = act_a->m_body;
    prismatic_joint_def.bodyB = act_b->m_body;
    prismatic_joint_def.localAnchorA = b2Vec2((float)anchor_a.x / (float)PhysicsActor::c_scale, (float)anchor_a.y / (float)PhysicsActor::c_scale);
    prismatic_joint_def.localAnchorB = b2Vec2((float)anchor_b.x / (float)PhysicsActor::c_scale, (float)anchor_b.y / (float)PhysicsActor::c_scale);
    prismatic_joint_def.collideConnected = collide;
    prismatic_joint_def.referenceAngle = (float)0;
    prismatic_joint_def.localAxisA.Set((float)joint_axis.x, (float)joint_axis.y);
    m_prismatic_joint = reinterpret_cast<b2PrismaticJoint*>((GameEngine::instance())->get_box2d_world()->CreateJoint(&prismatic_joint_def));
}

PhysicsPrismaticJoint::~PhysicsPrismaticJoint()
{
    (GameEngine::instance())->get_box2d_world()->DestroyJoint(m_prismatic_joint);
}

void PhysicsPrismaticJoint::enable_joint_limits(bool enable_limits, double lower_translation, double upper_translation)
{
    m_prismatic_joint->EnableLimit(enable_limits);
    m_prismatic_joint->SetLimits((float)lower_translation / (float)PhysicsActor::c_scale, (float)upper_translation / (float)PhysicsActor::c_scale);
}

void PhysicsPrismaticJoint::enable_motor(bool motor_enabled, double target_speed, double max_motor_force)
{
    m_prismatic_joint->EnableMotor(motor_enabled);
    m_prismatic_joint->SetMotorSpeed((float)target_speed / (float)PhysicsActor::c_scale);
    m_prismatic_joint->SetMaxMotorForce((float)max_motor_force);
}

double PhysicsPrismaticJoint::get_joint_translation() const
{
    return m_prismatic_joint->GetJointTranslation() * (float)PhysicsActor::c_scale;
}

// query joint limits
bool PhysicsPrismaticJoint::is_limit_enabled() const
{
    return m_prismatic_joint->IsLimitEnabled();
}

double PhysicsPrismaticJoint::get_lower_limit() const
{
    return m_prismatic_joint->GetLowerLimit() * (float)PhysicsActor::c_scale;
}

double PhysicsPrismaticJoint::get_upper_limit() const
{
    return m_prismatic_joint->GetUpperLimit() * (float)PhysicsActor::c_scale;
}

// query joint motor
bool PhysicsPrismaticJoint::is_motor_enabled() const
{
    return m_prismatic_joint->IsMotorEnabled();
}

double PhysicsPrismaticJoint::get_motor_speed() const
{
    return m_prismatic_joint->GetMotorSpeed() * (float)PhysicsActor::c_scale;
}

double PhysicsPrismaticJoint::get_motor_force(double delta_time) const
{
    return m_prismatic_joint->GetMotorForce(1 / (float)delta_time);
}