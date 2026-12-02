#pragma once

#include <box2d/box2d.h>

class String;
class ContactListener;

//! BodyType enumeration
//! @enum Box2D enumerations
enum class BodyType
{
    Static,
    Dynamic,
    Kinematic
};

//-----------------------------------------------------------------
// PhysicsActor Class
//-----------------------------------------------------------------
class PhysicsActor
{
public:
    //! constructor
    //! @param pos the position of the actor
    //! @param angle the angle of rotation of this actor
    //! @param bodyType BodyType is an Enumeration with three possible values. Eg. use BodyType::Dynamic
    PhysicsActor(float2 pos, double angle, BodyType body_type);

    //! Destructor
    virtual ~PhysicsActor();

    // C++11 make the class non-copyable
    PhysicsActor(PhysicsActor const&) = delete;
    PhysicsActor& operator=(PhysicsActor const&) = delete;

    //! Adds a box shape to this actor, the box is centered around the position of the actor
    //! @param width represents the width of the physics box
    //! @param height represents the height of the physics box
    //! @param restitution is the a value between 0 (full damping) and 1 (no energy loss). The default value is 0.8
    //! @param friction represents the static and dynamic friction.  The friction parameter is
    //! usually set between 0 and 1, but can be any non - negative value. A friction value of 0 turns off friction
    //!	and a value of 1 makes the friction strong. When the friction force is computed between two shapes,
    //!	Box2D must combine the friction parameters of the two parent fixtures.
    //! @param density represents the density of this shape.  The default density is 1
    //! @return true if the operation was successful

    bool add_box_shape(double width, double height, double restitution = 0.8, double friction = 0.7, double density = 1);
    bool add_box_shape_with_offset(double width, double height, float2 offset = float2(0, 0), double restitution = 0.8, double friction = 0.7, double density = 1);
    //! Adds a circle shape to the actor, the circle is centered around the position of the actor
    //! @param radius is the radius of the circle
    //! @param offset is position, relative to the body position
    //! @param restitution is the a value between 0 (full damping) and 1 (no energy loss). The default value is 0.8
    //! @param friction represents the static and dynamic friction.  The friction parameter is
    //! usually set between 0 and 1, but can be any non - negative value. A friction value of 0 turns off friction
    //!	and a value of 1 makes the friction strong. When the friction force is computed between two shapes,
    //!	Box2D must combine the friction parameters of the two parent fixtures.
    //! @param density represents the density of this shape.  The default density is 1
    //! @return true if the operation was successful
    bool add_circle_shape(double radius, float2 offset = float2(0, 0), double restitution = 0.8, double friction = 0.7, double density = 1);

    //! Adds a polygon shape to the actor, the polygon coordinates are relative to the position of the actor. Polygons must be convex.
    //! @param vertexArrRef is a std::vector containing float2 values that are representing the coordinates of the points of the polygon. There is a limit of 8 vertices per polygon!
    //! @param restitution is the a value between 0 (full damping) and 1 (no energy loss)
    //! @param friction represents the static and dynamic friction.  The friction parameter is
    //! usually set between 0 and 1, but can be any non - negative value. A friction value of 0 turns off friction
    //!	and a value of 1 makes the friction strong. When the friction force is computed between two shapes,
    //!	Box2D must combine the friction parameters of the two parent fixtures.
    //! @param density represents the density of this shape.  The default density is 1
    //! @return true if the operation was successful
    bool add_polygon_shape(std::vector<float2> const& vertices, double restitution = 0.8, double friction = 0.7, double density = 1);

    //! Adds a chain shape to the actor. A chain is a line list that provides two-sided collision.
    //! Torque can not be applied to this shape!!
    //! @param vertexArrRef is a std::vector containing float2 values that are representing the coordinates of the points of the line list
    //! @param restitution is the a value between 0 (full damping) and 1 (no energy loss)
    //! @param friction represents the static and dynamic friction.  The friction parameter is
    //! usually set between 0 and 1, but can be any non - negative value. A friction value of 0 turns off friction
    //!	and a value of 1 makes the friction strong. When the friction force is computed between two shapes,
    //!	Box2D must combine the friction parameters of the two parent fixtures.
    //! @param density represents the density of this shape.  The default density is 1
    //! @return true if the operation was successful
    bool add_chain_shape(std::vector<float2> const& vertices, bool closed, double restitution = 0.8, double friction = 0.7, double density = 1);

    //! Sets the name of this actor
    //! @param name is the String containing the name
    void set_name(string const& name);

    //! Returns the name of this actor
    string get_name();

    //! Returns the position of this actor
    float2 get_position();

    //! Sets the positon of this actor
    //! param position is the new position for this actor
    void set_position(float2 const& position);

    //! Returns the angle of this actor
    double get_angle();

    //! Sets the actors angle
    void set_angle(double angle);

    //! Sets velocity of the actor
    //! @param velocity is the new velocity
    void set_linear_velocity(float2 const& velocity);

    //! Gets velocity of the actor
    //! @return the velocity vector
    float2 get_linear_velocity();

    //! Sets angular velocity of the actor
    //! @param velocity is the new angular velocity
    void set_angular_velocity(double velocity);

    //! Gets the angular velocity of the actor
    //! @return the angular velocity
    double get_angular_velocity();

    //! Returns the total mass of the actor
    double get_mass();

    //! Enables or disables rotation of this actor
    //! @param fixedRotation when set to true, it disables rotation of this actor
    void set_fixed_rotation(bool fixed_rotation);

    //! Returns the state of fixed rotation.
    //! true: rotation is fixed
    //! false: rotation enabled
    bool is_fixed_rotation();

    //! prevent dynamic bodies from tunneling through dynamic bodies. Use it wisely for performance reasons.
    //! @param bullet if true, this treats the actor as a fast moving entity
    void set_bullet(bool bullet);

    //! You may wish a body to be created but not participate in collision or dynamics.
    //! @param active if false this will prevent the actor to participate in collision or dynamics
    void set_active(bool active);

    //! each Actor has a 'gravity scale' to strengthen or weaken the effect of the world's gravity on it.
    //! @param scale e.g. when set to 0 the object will not react to gravity
    void set_gravity_scale(double scale);

    // adds this actor to the list of actors that can report via the BeginContact and EndContact methods
    // @ptr is the pointer of an object of a class that is derived from the PhysicsBase class
    // void AddContact(void* ptr);

    //! test a point for overlap
    bool is_point_in_actor(float2 const& point);

    //! test a point for overlap
    bool is_point_in_actor(POINT const& point);

    //! setting to true will cause the actor to be like a ghost, no collisions with other actors.
    //! Trigger events will be generated when another actor overlaps.
    //! @param trigger set to true will cause the actor to be like a trigger
    void set_trigger(bool trigger);

    void set_friction(double friction);
    double get_friction();
    //! setting to true will cause the actor to be like a ghost, no collisions with other actors.
    //! NO trigger events will be generated when another actor overlaps.
    //! @param trigger set to true will cause the actor to be like a ghost
    void set_ghost(bool ghost);

    //! cast a ray at a shape to get the point of first intersection and normal vector. No hit will register
    //! if the ray starts inside the shape.
    //! returns true if an intersection point was found
    //! @param point1 first point of the ray
    //! @param point2 second point of the ray
    //! @param intersectionRef resulting intersection point
    //! @param normalRef resulting normal on the surface of intersection point
    //! @param fractionRef resulting fraction of the intersection is a value between 0 and 1 where
    //!        0 -> intersection at point1
    //!        1 -> intersection at point2
    bool raycast(float2 point1, float2 point2, float2& intersection, float2& normal, double& fraction);

    //! forces act gradually over time to change the velocity of a body. Use this with the KeyboardKeyDown.
    //! @param force is the force vector that is to be applied on the actor
    //! @param offsetPoint is the point at which we apply the force/impulse in object space (according to the position of the physics actor)
    void apply_force(float2 force, float2 offset_point = float2());

    //! forces act gradually over time to change the velocity of a body. Use this with the KeyboardKeyDown.
    //! @param torque is the torque that is to be applied on the actor
    void apply_torque(double torque);

    //! impulses can change a body's velocity immediately. Use Impulse with KeyBoardKeyPressed.
    //! @param force is the force vector that is to be applied on the actor
    //! @param offsetPoint is the point at which we apply the force/impulse in object space (according to the position of the physics actor)
    void apply_linear_impulse(float2 impulse, float2 offset_point = float2());

    //! impulses can change a body's velocity immediately. Use Impulse with KeyBoardKeyPressed.
    //! @param impulse is the impulse that is to be applied on the actor
    void apply_angular_impulse(double impulse);

    //! if one of this actors shapes overlap with one of the other actor this will return true
    //! @param otherActor is the pointer of the other actor object
    bool is_overlapping(PhysicsActor* other_actor);

    //! retrieve a list of all the touching contact points
    //! @return a std::vector containing all the touching contact points
    std::vector<float2> get_contact_list();

    //! add this object to the contactlistener. This must be an object of a class that is derived from the ContactListener Class
    //! listener is "this": the pointer of the object derived from the contactlistener class
    void add_contact_listener(ContactListener* listener);

    //! remove this object from the contactlistener. This must be an object of a class that is derived from the ContactListener Class
    //! listener is "this": the pointer of the object derived from the contactlistener class
    void remove_contact_listener(ContactListener* listener);

    //! return the ContactListener pointer that was stored through AddContactListener. This can be a nullptr.
    ContactListener* get_contact_listener();

    // TODOOOO
    //! Sets the category for a collision filtering
    //! see http://www.iforce2d.net/b2dtut/collision-filtering
    void set_collision_filter(b2Filter const& filter);
    b2Filter get_collision_filter();

    // Internal use. Box2D has constrains to dimensions of objects, pixels are not meters
    static int const c_scale = 100;

private:
    // apply the state of m_is_ghost to this fixture
    void apply_ghost(b2Fixture* fixture);
    void apply_trigger(b2Fixture* fixture);
    //! we have a lot of friends here
    friend class PhysicsRevoluteJoint;
    friend class PhysicsPrismaticJoint;
    friend class PhysicsDistanceJoint;
    friend class PhysicsWeldJoint;

    //! private internal member function, not for students
    bool set_body(float2 pos, double angle, BodyType body_type);

    bool m_is_ghost = false;
    bool m_is_trigger = false;
    string m_name;
    b2Body* m_body = nullptr;
};
