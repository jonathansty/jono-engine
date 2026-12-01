#pragma once

#include <box2d/box2d.h>

class PhysicsActor;

class PhysicsRevoluteJoint
{
public:
    //! A revolute joint forces two physics actors to share a common anchor point, often called a hinge point. The revolute joint has a single degree of freedom : the relative rotation of the two physics	actors. This is called the joint angle.
    //! To specify a revolute you need to provide two physics actors and a single anchor point in world space. The initialization function assumes that the physics actors are already in the correct position.
    //! Always delete joint before deleting the attached actors
    //! Deleting an actor attached to the joint will allways delete the internal Box2D joint.
    //! @param actAPtr: The first actor that is attached to this joint.
    //! @param anchorA: The local anchor point relative to actA's origin.
    //! @param actBPtr: The second actor that is attached to this joint.
    //! @param anchorB: The local anchor point relative to actB's origin.
    //! @param collide: if true the actors attached to this joint will collide
    //! @param referenceAngle: an angle between bodies considered to be zero for the joint angle. See http://www.iforce2d.net/b2dtut/joints-revolute
    PhysicsRevoluteJoint(PhysicsActor* act_a, float2 anchor_a, PhysicsActor* act_b, float2 anchor_b, bool collide = false, double reference_angle = 0);
    virtual ~PhysicsRevoluteJoint();
    // C++11 make the class non-copyable
    PhysicsRevoluteJoint(PhysicsRevoluteJoint const&) = delete;
    PhysicsRevoluteJoint& operator=(PhysicsRevoluteJoint const&) = delete;

    //! A joint limit forces the joint angle to remain between a lower and upper bound. The limit will apply as	much torque as needed to make this happen. The limit range should include zero, otherwise the joint	will lurch when the simulation begins.
    //! @param enableLimits: enable or disable the angle limits
    //! @param lowerAngle: if enabled, his specifies the lower angle
    //! @param upperAngle: if enabled, his specifies the upper angle
    void enable_joint_limits(bool enable_limits, double lower_angle, double upper_angle);

    //! A joint motor allows you to specify the joint speed (the time derivative of the angle). The speed can be negative or positive.A motor can have infinite force, but this is usually not desirable
    //! @param enableMotor: enable or disable the motor
    //! @param targetSpeed: if enabled, his specifies the target speed in radians per second
    //! @param maxMotorTorque: if enabled, his specifies the maximum torque
    void enable_motor(bool motor_enabled, double target_speed = 0, double max_motor_torque = 0);

    //! returns true if the limits are enabled
    bool is_limit_enabled() const;

    //! returns the lower limit angle in radians
    double get_lower_limit() const;

    //! returns the upper limit angle in radians
    double get_upper_limit() const;

    //! returns true if the motor is enabled
    bool is_motor_enabled() const;

    //! returns the motor speed in radians per second
    double get_motor_speed() const;

    //! returns the angle of the joint in radians
    double get_joint_angle() const;

    //! returns the reference angle
    double get_reference_angle() const;

    //! returns the torque
    //! @param deltaTime is the time as given by the GameTick method
    double get_motor_torque(double delta_time) const;

private:
    b2RevoluteJoint* m_revolute_joint = nullptr;
};
