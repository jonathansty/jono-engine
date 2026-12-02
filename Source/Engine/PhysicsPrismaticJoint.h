#pragma once

#include <box2d/box2d.h>

class PhysicsActor;

class PhysicsPrismaticJoint
{
public:
    //! A prismatic joint (aka slider joint) allows for relative translation of two bodies along a specified axis. A prismatic joint prevents relative rotation.Therefore, a prismatic joint has a single degree of freedom.
    //! To specify a prismatic you need to provide two physics actors. The initialization function assumes that the physics actors are already in the correct position.
    //! Always delete joint before deleting the attached actors
    //! Deleting an actor attached to the joint will allways delete the internal Box2D joint.
    //! @param actAPtr: The first actor that is attached to this joint.
    //! @param anchorA: The local anchor point relative to actA's origin.
    //! @param actBPtr: The second actor that is attached to this joint.
    //! @param anchorB: The local anchor point relative to actB's origin.
    //! @param jointAxis: The axis along which the physics actors will move according to each other. This axis is fixed in the two bodies and follows their motion.
    //! @param collide: if true the actors attached to this joint will collide
    PhysicsPrismaticJoint(PhysicsActor* act_a, float2 anchor_a, PhysicsActor* act_b, float2 anchor_b, float2 joint_axis, bool collide = false);
    virtual ~PhysicsPrismaticJoint();

    // C++11 make the class non-copyable
    PhysicsPrismaticJoint(PhysicsPrismaticJoint const&) = delete;
    PhysicsPrismaticJoint& operator=(PhysicsPrismaticJoint const&) = delete;

    //! A joint limit forces the joint angle to remain between a lower and upper bound. The limit will apply as	much torque as needed to make this happen. The limit range should include zero, otherwise the joint	will lurch when the simulation begins.
    //! @param enableLimits: enable or disable the translation limits
    //! @param lowerTranslation: if enabled, his specifies the lower translation
    //! @param upperTranslation: if enabled, his specifies the upper translation
    void enable_joint_limits(bool enable_limits, double lower_translation, double upper_translation);

    //! A joint motor allows you to specify the joint speed (the time derivative of the angle). The speed can be negative or positive.A motor can have infinite force, but this is usually not desirable
    //! @param enableMotor: enable or disable the motor
    //! @param targetSpeed: if enabled, his specifies the target speed in pixels per second
    //! @param maxMotorForce: if enabled, his specifies the maximum force
    void enable_motor(bool motor_enabled, double target_speed = 0, double max_motor_force = 0);

    //! returns the current translation of the motor
    double get_joint_translation() const;

    //! returns true if the limits are enabled
    bool is_limit_enabled() const;

    //! returns the lower translation limit
    double get_lower_limit() const;

    //! returns the upper translation limit
    double get_upper_limit() const;

    //! returns true if the motor is enabled
    bool is_motor_enabled() const;

    //! returns the current motor speed
    double get_motor_speed() const;

    //! returns the current motor force
    double get_motor_force(double delta_time) const;

private:
    b2PrismaticJoint* m_prismatic_joint = nullptr;
};
