#include "engine.pch.h"

#include "PhysicsRevoluteJoint.h"
#include "PhysicsActor.h"

#include "GameEngine.h"

PhysicsRevoluteJoint::PhysicsRevoluteJoint(PhysicsActor* act_a, float2 anchor_a, PhysicsActor* act_b, float2 anchor_b, bool collide, double reference_angle)
{
    b2RevoluteJointDef revolute_joint_def;
    revolute_joint_def.bodyA = act_a->m_body;
    revolute_joint_def.bodyB = act_b->m_body;
    revolute_joint_def.localAnchorA = b2Vec2((float)anchor_a.x / (float)PhysicsActor::c_scale, (float)anchor_a.y / (float)PhysicsActor::c_scale);
    revolute_joint_def.localAnchorB = b2Vec2((float)anchor_b.x / (float)PhysicsActor::c_scale, (float)anchor_b.y / (float)PhysicsActor::c_scale);
    revolute_joint_def.collideConnected = collide;
    revolute_joint_def.referenceAngle = (float)reference_angle;

    m_revolute_joint = reinterpret_cast<b2RevoluteJoint*>((GameEngine::instance())->get_box2d_world()->CreateJoint(&revolute_joint_def));
}

PhysicsRevoluteJoint::~PhysicsRevoluteJoint()
{
    (GameEngine::instance())->get_box2d_world()->DestroyJoint(m_revolute_joint);
}

void PhysicsRevoluteJoint::enable_joint_limits(bool enable_limits, double lower_angle, double upper_angle)
{
    m_revolute_joint->EnableLimit(enable_limits);
    m_revolute_joint->SetLimits((float)lower_angle, (float)upper_angle);
}

void PhysicsRevoluteJoint::enable_motor(bool motor_enabled, double target_speed, double max_motor_torque)
{
    m_revolute_joint->EnableMotor(motor_enabled);
    m_revolute_joint->SetMotorSpeed((float)target_speed);
    m_revolute_joint->SetMaxMotorTorque((float)max_motor_torque);
}

// query joint limits
bool PhysicsRevoluteJoint::is_limit_enabled() const
{
    return m_revolute_joint->IsLimitEnabled();
}

double PhysicsRevoluteJoint::get_lower_limit() const
{
    return m_revolute_joint->GetLowerLimit();
}

double PhysicsRevoluteJoint::get_upper_limit() const
{
    return m_revolute_joint->GetUpperLimit();
}

// query joint motor
bool PhysicsRevoluteJoint::is_motor_enabled() const
{
    return m_revolute_joint->IsMotorEnabled();
}

double PhysicsRevoluteJoint::get_motor_speed() const
{
    return m_revolute_joint->GetMotorSpeed();
}

double PhysicsRevoluteJoint::get_joint_angle() const
{
    return m_revolute_joint->GetJointAngle();
}

double PhysicsRevoluteJoint::get_reference_angle() const
{
    return m_revolute_joint->GetReferenceAngle();
}

double PhysicsRevoluteJoint::get_motor_torque(double delta_time) const
{
    return m_revolute_joint->GetMotorTorque(1 / (float)delta_time);
}