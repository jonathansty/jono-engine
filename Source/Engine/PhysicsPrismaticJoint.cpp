#include "engine.pch.h"

#include "GameEngine.h"

#include "PhysicsPrismaticJoint.h"
#include "PhysicsActor.h"

PhysicsPrismaticJoint::PhysicsPrismaticJoint(PhysicsActor* act_a_ptr, float2 anchor_a, PhysicsActor* act_b_ptr, float2 anchor_b, float2 joint_axis, bool collide)
{
    b2PrismaticJointDef prismatic_joint_def;
    prismatic_joint_def.bodyA = act_a_ptr->m_body_ptr;
    prismatic_joint_def.bodyB = act_b_ptr->m_body_ptr;
    prismatic_joint_def.localAnchorA = b2Vec2((float)anchor_a.x / (float)PhysicsActor::c_scale, (float)anchor_a.y / (float)PhysicsActor::c_scale);
    prismatic_joint_def.localAnchorB = b2Vec2((float)anchor_b.x / (float)PhysicsActor::c_scale, (float)anchor_b.y / (float)PhysicsActor::c_scale);
    prismatic_joint_def.collideConnected = collide;
    prismatic_joint_def.referenceAngle = (float)0;
    prismatic_joint_def.localAxisA.Set((float)joint_axis.x, (float)joint_axis.y);
    m_prismatic_joint_ptr = reinterpret_cast<b2PrismaticJoint*>((GameEngine::instance())->get_box2d_world()->CreateJoint(&prismatic_joint_def));
}

PhysicsPrismaticJoint::~PhysicsPrismaticJoint()
{
    (GameEngine::instance())->get_box2d_world()->DestroyJoint(m_prismatic_joint_ptr);
}

void PhysicsPrismaticJoint::EnableJointLimits(bool enable_limits, double lower_translation, double upper_translation)
{
    m_prismatic_joint_ptr->EnableLimit(enable_limits);
    m_prismatic_joint_ptr->SetLimits((float)lower_translation / (float)PhysicsActor::c_scale, (float)upper_translation / (float)PhysicsActor::c_scale);
}

void PhysicsPrismaticJoint::EnableMotor(bool enable_motor, double target_speed, double max_motor_force)
{
    m_prismatic_joint_ptr->EnableMotor(enable_motor);
    m_prismatic_joint_ptr->SetMotorSpeed((float)target_speed / (float)PhysicsActor::c_scale);
    m_prismatic_joint_ptr->SetMaxMotorForce((float)max_motor_force);
}

double PhysicsPrismaticJoint::GetJointTranslation() const
{
    return m_prismatic_joint_ptr->GetJointTranslation() * (float)PhysicsActor::c_scale;
}

// query joint limits
bool PhysicsPrismaticJoint::IsLimitEnabled() const
{
    return m_prismatic_joint_ptr->IsLimitEnabled();
}

double PhysicsPrismaticJoint::GetLowerLimit() const
{
    return m_prismatic_joint_ptr->GetLowerLimit() * (float)PhysicsActor::c_scale;
}

double PhysicsPrismaticJoint::GetUpperLimit() const
{
    return m_prismatic_joint_ptr->GetUpperLimit() * (float)PhysicsActor::c_scale;
}

// query joint motor
bool PhysicsPrismaticJoint::IsMotorEnabled() const
{
    return m_prismatic_joint_ptr->IsMotorEnabled();
}

double PhysicsPrismaticJoint::GetMotorSpeed() const
{
    return m_prismatic_joint_ptr->GetMotorSpeed() * (float)PhysicsActor::c_scale;
}

double PhysicsPrismaticJoint::GetMotorForce(double delta_time) const
{
    return m_prismatic_joint_ptr->GetMotorForce(1 / (float)delta_time);
}