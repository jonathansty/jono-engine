#include "engine.pch.h"

#include "PhysicsRevoluteJoint.h"
#include "PhysicsActor.h"

#include "GameEngine.h"

PhysicsRevoluteJoint::PhysicsRevoluteJoint(PhysicsActor* act_a_ptr, float2 anchor_a, PhysicsActor* act_b_ptr, float2 anchor_b, bool collide, double reference_angle)
{
    b2RevoluteJointDef revolute_joint_def;
    revolute_joint_def.bodyA = act_a_ptr->m_body_ptr;
    revolute_joint_def.bodyB = act_b_ptr->m_body_ptr;
    revolute_joint_def.localAnchorA = b2Vec2((float)anchor_a.x / (float)PhysicsActor::c_scale, (float)anchor_a.y / (float)PhysicsActor::c_scale);
    revolute_joint_def.localAnchorB = b2Vec2((float)anchor_b.x / (float)PhysicsActor::c_scale, (float)anchor_b.y / (float)PhysicsActor::c_scale);
    revolute_joint_def.collideConnected = collide;
    revolute_joint_def.referenceAngle = (float)reference_angle;

    m_revolute_joint_ptr = reinterpret_cast<b2RevoluteJoint*>((GameEngine::instance())->get_box2d_world()->CreateJoint(&revolute_joint_def));
}

PhysicsRevoluteJoint::~PhysicsRevoluteJoint()
{
    (GameEngine::instance())->get_box2d_world()->DestroyJoint(m_revolute_joint_ptr);
}

void PhysicsRevoluteJoint::EnableJointLimits(bool enable_limits, double lower_angle, double upper_angle)
{
    m_revolute_joint_ptr->EnableLimit(enable_limits);
    m_revolute_joint_ptr->SetLimits((float)lower_angle, (float)upper_angle);
}

void PhysicsRevoluteJoint::EnableMotor(bool enable_motor, double target_speed, double max_motor_torque)
{
    m_revolute_joint_ptr->EnableMotor(enable_motor);
    m_revolute_joint_ptr->SetMotorSpeed((float)target_speed);
    m_revolute_joint_ptr->SetMaxMotorTorque((float)max_motor_torque);
}

// query joint limits
bool PhysicsRevoluteJoint::IsLimitEnabled() const
{
    return m_revolute_joint_ptr->IsLimitEnabled();
}

double PhysicsRevoluteJoint::GetLowerLimit() const
{
    return m_revolute_joint_ptr->GetLowerLimit();
}

double PhysicsRevoluteJoint::GetUpperLimit() const
{
    return m_revolute_joint_ptr->GetUpperLimit();
}

// query joint motor
bool PhysicsRevoluteJoint::IsMotorEnabled() const
{
    return m_revolute_joint_ptr->IsMotorEnabled();
}

double PhysicsRevoluteJoint::GetMotorSpeed() const
{
    return m_revolute_joint_ptr->GetMotorSpeed();
}

double PhysicsRevoluteJoint::GetJointAngle() const
{
    return m_revolute_joint_ptr->GetJointAngle();
}

double PhysicsRevoluteJoint::GetReferenceAngle() const
{
    return m_revolute_joint_ptr->GetReferenceAngle();
}

double PhysicsRevoluteJoint::GetMotorTorque(double delta_time) const
{
    return m_revolute_joint_ptr->GetMotorTorque(1 / (float)delta_time);
}