#pragma once

#include <box2d/box2d.h>

class PhysicsActor;

class PhysicsDistanceJoint
{
public:
    //! PhysicsDistanceJoint: the distance between two points on two bodies must be constant
    //! Joints between static and/or kinematic bodies are allowed, but have no effect and use some processing time.
    //! Always delete joint before deleting the attached actors
    //! Deleting an actor attached to the joint will allways delete the internal Box2D joint.
    //! @param actAPtr: The first actor that is attached to this joint.
    //! @param anchorA: The local anchor point relative to actA's origin.
    //! @param actBPtr: The second actor that is attached to this joint.
    //! @param anchorB: The local anchor point relative to actB's origin.
    //! @param length: The natural length between the anchor points.
    //! @param frequencyHz: The mass-spring-damper frequency in Hertz. A value of 0
    //! @param dampingRatio: disables softness. The damping ratio. 0 = no damping, 1 = critical damping.
    PhysicsDistanceJoint(PhysicsActor* act_a_ptr, float2 anchor_a, PhysicsActor* act_b_ptr, float2 anchor_b, double length = 1, double damping_ratio = 0);
    virtual ~PhysicsDistanceJoint();
    // C++11 make the class non-copyable
    PhysicsDistanceJoint(PhysicsDistanceJoint const&) = delete;
    PhysicsDistanceJoint& operator=(PhysicsDistanceJoint const&) = delete;

    //! Get the distance between the two anchor locations
    double GetLength() const;

    //! Set the distance between the anchor locations
    //! @param length: The natural length between the anchor points.
    void SetLength(double length);

    double GetDampingRatio() const;
    void SetDampingRatio(double damping_ratio);

    //! Get the reaction force applied to actorA at the anchor point in Newton.
    //! This reaction force can be used to break joints or trigger other game events
    //! @param deltaTime is the time as given by the GameTick method
    float2 GetReactionForce(double delta_time) const;

    //! Get the reaction torque applied to actorA at the anchor point in Newton.
    //! This reaction force can be used to break joints or trigger other game events
    //! Unit is N*m. This is always zero for a distance joint.
    //! @param deltaTime is the time as given by the GameTick method
    double GetReactionTorque(double delta_time) const;

private:
    b2DistanceJoint* m_distance_joint_ptr = nullptr;
};
