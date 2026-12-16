#include "engine.pch.h" //for compiler

#include "GameEngine.h"
#include "PhysicsActor.h"

// http://www.iforce2d.net/b2dtut
// http://box2d.org/manual.pdf

PhysicsActor::PhysicsActor(float2 pos, double angle, BodyType body_type)
  : m_body(nullptr)
{
    set_body(pos, angle, body_type);
}

PhysicsActor::~PhysicsActor()
{
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        fixture->GetUserData().pointer = 0;
    }

    // remove the body from the scene
    (GameEngine::instance())->get_box2d_world()->DestroyBody(m_body);
    // from here, there can be a jump to GameEngine::EndContact !!
    m_body = nullptr;
}

void PhysicsActor::set_name(string const& name)
{
    m_name = name.c_str();
}

string PhysicsActor::get_name()
{
    return m_name;
}

bool PhysicsActor::set_body(float2 pos, double angle, BodyType body_type)
{
    b2BodyDef body_def;
    // Define the dynamic body. We set its position and call the body factory.
    switch (body_type)
    {
        case BodyType::Dynamic:
            body_def.type = b2_dynamicBody;
            break;
        case BodyType::Static:
            body_def.type = b2_staticBody;
            break;
        case BodyType::Kinematic:
            body_def.type = b2_kinematicBody;
            break;
    }

    // rescale to Box2D coordinates
    pos /= c_scale;

    body_def.position.Set((float)(pos.x), (float)(pos.y));
    body_def.angle = (float)angle;

    m_body = (GameEngine::instance())->get_box2d_world()->CreateBody(&body_def);

    if (m_body == nullptr)
        return false;
    return true;
}

bool PhysicsActor::add_box_shape(double width, double height, double restitution, double friction, double density)
{
    b2FixtureDef fixture_def;
    width /= c_scale;
    height /= c_scale;

    // The extents are the half-widths of the box.
    b2PolygonShape shape;
    shape.SetAsBox((float)width / 2, (float)height / 2);
    // Define the dynamic body fixture.
    fixture_def.shape = &shape;

    fixture_def.restitution = (float)restitution;
    // Set the box density to be non-zero, so it will be dynamic.
    if (m_body->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture = m_body->CreateFixture(&fixture_def);
    if (fixture == nullptr)
        return false;
    apply_ghost(fixture);
    apply_trigger(fixture);
    return true;
}
bool PhysicsActor::add_box_shape_with_offset(double width, double height, float2 offset, double restitution, double friction, double density)
{
    b2FixtureDef fixture_def;
    width /= c_scale;
    height /= c_scale;

    // The extents are the half-widths of the box.
    b2PolygonShape shape;
    shape.SetAsBox((float)width / 2, (float)height / 2, b2Vec2((float)offset.x, (float)offset.y), 0);
    // Define the dynamic body fixture.
    fixture_def.shape = &shape;

    fixture_def.restitution = (float)restitution;
    // Set the box density to be non-zero, so it will be dynamic.
    if (m_body->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture = m_body->CreateFixture(&fixture_def);
    if (fixture == nullptr)
        return false;
    apply_ghost(fixture);
    apply_trigger(fixture);
    return true;
}

bool PhysicsActor::add_circle_shape(double radius, float2 offset, double restitution, double friction, double density)
{
    b2FixtureDef fixture_def;
    radius /= c_scale;
    // The extents are the half-widths of the box.
    b2CircleShape circle;
    // position, relative to body position
    circle.m_p.Set((float)offset.x / c_scale, (float)offset.y / c_scale);
    // radius
    circle.m_radius = (float)radius;

    // Define the dynamic body fixture.
    fixture_def.shape = &circle;

    fixture_def.restitution = (float)restitution;
    // Set the box density to be non-zero, so it will be dynamic.
    if (m_body->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture = m_body->CreateFixture(&fixture_def);
    if (fixture == nullptr)
        return false;
    apply_ghost(fixture);
    apply_trigger(fixture);
    return true;
}

bool PhysicsActor::add_polygon_shape(std::vector<float2> const& vertices, double restitution, double friction, double density)
{
    b2FixtureDef fixture_def;
    std::vector<b2Vec2> vec_arr;
    // scale to phyics units
    for (size_t i = 0; i < vertices.size(); i++)
    {
        vec_arr.push_back(b2Vec2((float)vertices[i].x / c_scale, (float)vertices[i].y / c_scale));
    }

    // pass array to the shape
    b2PolygonShape polygon_shape;
    polygon_shape.Set(vec_arr.data(), int32(vec_arr.size()));

    // Define the dynamic body fixture.
    fixture_def.shape = &polygon_shape;

    fixture_def.restitution = (float)restitution;
    // Set the box density to be non-zero, so it will be dynamic.
    if (m_body->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture = m_body->CreateFixture(&fixture_def);
    if (fixture == nullptr)
        return false;
    apply_ghost(fixture);
    apply_trigger(fixture);
    return true;
}

bool PhysicsActor::add_chain_shape(std::vector<float2> const& vertices, bool closed, double restitution, double friction, double density)
{
    b2FixtureDef fixture_def;
    std::vector<b2Vec2> vec_arr;

    // seems that svg start vectex and end vertex are sometimes too close together or coincide,
    // causing a crash in Box2D -> remove the last element
    // check the distance between begin and end points, omit the end point
    int omit_last_vertex = 0;
    float2 v = vertices[0] - vertices[vertices.size() - 1];
    if (float(hlslpp::sqrt(hlslpp::dot(v, v))) < 0.1f)
    {
        omit_last_vertex = 1;
    }

    for (size_t i = 0; i < (vertices.size() - omit_last_vertex); i++)
    {
        vec_arr.push_back(b2Vec2((float)vertices[i].x / c_scale, (float)vertices[i].y / c_scale));
    }

    // pass array to the shape
    b2ChainShape chain_shape;
    if (closed)
    {
        chain_shape.CreateLoop(vec_arr.data(), int32(vec_arr.size()));
    }
    else
    {
        chain_shape.CreateChain(vec_arr.data(), int32(vec_arr.size()), vec_arr[0], vec_arr[vec_arr.size() - 1]);
    };

    // Define the dynamic body fixture.
    fixture_def.shape = &chain_shape;

    fixture_def.restitution = (float)restitution;
    // Set the box density to be non-zero, so it will be dynamic.
    if (m_body->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture = m_body->CreateFixture(&fixture_def);
    if (fixture == nullptr)
        return false;

    apply_ghost(fixture);
    apply_trigger(fixture);

    return true;
}

float2 PhysicsActor::get_position()
{
    b2Vec2 position = m_body->GetPosition();
    return float2(position.x, position.y) * c_scale;
}

void PhysicsActor::set_position(float2 const& position)
{
    m_body->SetTransform(b2Vec2((float)(position.x / c_scale), (float)(position.y / c_scale)), m_body->GetAngle());
    m_body->SetAwake(true);
}

double PhysicsActor::get_angle()
{
    float angle = m_body->GetAngle();
    return angle;
}

void PhysicsActor::set_angle(double angle)
{
    m_body->SetTransform(m_body->GetPosition(), (float)angle);
    m_body->SetAwake(true);
}

void PhysicsActor::set_linear_velocity(float2 const& velocity)
{
    float2 vel = velocity / c_scale;
    m_body->SetLinearVelocity(b2Vec2((float)velocity.x, (float)velocity.y));
    m_body->SetAwake(true);
}

float2 PhysicsActor::get_linear_velocity()
{
    b2Vec2 v = m_body->GetLinearVelocity();
    return float2(v.x, v.y) * c_scale;
}

void PhysicsActor::set_angular_velocity(double velocity)
{
    m_body->SetAngularVelocity((float)velocity);
    m_body->SetAwake(true);
}

double PhysicsActor::get_angular_velocity()
{
    return m_body->GetAngularVelocity();
}

double PhysicsActor::get_mass()
{
    return m_body->GetMass() * c_scale;
}

void PhysicsActor::set_fixed_rotation(bool fixed_rotation)
{
    m_body->SetFixedRotation(fixed_rotation);
}

bool PhysicsActor::is_fixed_rotation()
{
    return m_body->IsFixedRotation();
}

void PhysicsActor::set_bullet(bool bullet)
{
    m_body->SetBullet(bullet);
}

void PhysicsActor::set_active(bool active)
{
    m_body->SetEnabled(active);
}

void PhysicsActor::set_gravity_scale(double scale)
{
    m_body->SetGravityScale((float)scale);
}

bool PhysicsActor::raycast(float2 point1, float2 point2, float2& intersection, float2& normal, double& fraction)
{
    point1 /= c_scale;
    point2 /= c_scale;
    b2Transform transform;
    // transform.SetIdentity();
    transform.Set(m_body->GetPosition(), m_body->GetAngle());
    b2RayCastInput input;
    input.p1.Set((float)point1.x, (float)point1.y);
    input.p2.Set((float)point2.x, (float)point2.y);
    input.maxFraction = 1.0f;
    b2RayCastOutput output{}, closest_output{};
    closest_output.fraction = 1; // start with end of line as p2
    // check every fixture of every body to find closest
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        // A child index is included for chain shapes because the ray cast will only	check a single edge at a time.
        for (int edge_index = 0; edge_index < fixture->GetShape()->GetChildCount(); ++edge_index)
        {
            bool hit = fixture->GetShape()->RayCast(&output, input, transform, edge_index);
            if (hit)
            {
                if (output.fraction < closest_output.fraction)
                    closest_output = output;
            }
        }
    }
    if (closest_output.fraction < 1)
    {
        b2Vec2 hit_point = input.p1 + closest_output.fraction * (input.p2 - input.p1);
        intersection = float2(hit_point.x, hit_point.y) * c_scale;
        normal = float2(output.normal.x, output.normal.y);
        fraction = output.fraction;
        return true;
    }
    // no intersection
    return false;
}

void PhysicsActor::apply_force(float2 force, float2 offset_point)
{
    force /= (c_scale * c_scale);
    if (offset_point.x == 0 && offset_point.y == 0)
    {
        m_body->ApplyForceToCenter(b2Vec2((float)force.x, (float)force.y), true);
    }
    else
    {
        b2Vec2 p = m_body->GetWorldPoint(b2Vec2((float)offset_point.x / c_scale, (float)offset_point.y / c_scale));
        m_body->ApplyForce(b2Vec2((float)force.x, (float)force.y), p, true);
    }
}

void PhysicsActor::apply_torque(double torque)
{
    torque /= (c_scale * c_scale);
    m_body->ApplyTorque((float)torque, true);
}

void PhysicsActor::apply_linear_impulse(float2 impulse, float2 offset_point)
{
    impulse /= (c_scale * c_scale);
    b2Vec2 p = m_body->GetWorldPoint(b2Vec2((float)offset_point.x / c_scale, (float)offset_point.y / c_scale));
    m_body->ApplyLinearImpulse(b2Vec2((float)impulse.x, (float)impulse.y), p, true);
}

void PhysicsActor::apply_angular_impulse(double impulse)
{
    impulse /= (c_scale * c_scale);
    m_body->ApplyAngularImpulse((float)impulse, true);
}
void PhysicsActor::set_friction(double friction)
{
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        if (friction > 0)
        {
            fixture->SetFriction((float)friction);
        }
    }
}
double PhysicsActor::get_friction()
{
    double friction = 0;
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        friction = fixture->GetFriction();
    }
    return friction;
}
void PhysicsActor::set_trigger(bool trigger)
{
    m_is_trigger = trigger;
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        apply_trigger(fixture);
    }
}

void PhysicsActor::apply_trigger(b2Fixture* fixture)
{
    fixture->SetSensor(m_is_trigger);
}

void PhysicsActor::set_ghost(bool ghost)
{
    m_is_ghost = ghost;

    // apply the setting to all fixtures
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        apply_ghost(fixture);
    }
}

void PhysicsActor::apply_ghost(b2Fixture* fixture)
{
    if (m_is_ghost)
    {
        b2Filter filter;
        filter.maskBits = 0;
        fixture->SetFilterData(filter);
    }
    else
    {
        b2Filter filter;
        filter.maskBits = 0xFFFF;
        fixture->SetFilterData(filter);
    }
}

bool PhysicsActor::is_point_in_actor(float2 const& point)
{
    bool hit = false;
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr && !hit; fixture = fixture->GetNext())
    {
        hit = fixture->TestPoint(b2Vec2((float)point.x / c_scale, (float)point.y / c_scale));
    }
    return hit;
}

bool PhysicsActor::is_point_in_actor(POINT const& point)
{
    bool hit = false;
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr && !hit; fixture = fixture->GetNext())
    {
        hit = fixture->TestPoint(b2Vec2((float)point.x / c_scale, (float)point.y / c_scale));
    }
    return hit;
}

bool PhysicsActor::is_overlapping(PhysicsActor* other_actor)
{
    b2Transform transform;
    transform.Set(m_body->GetPosition(), m_body->GetAngle());
    b2Transform other_transform;
    other_transform.Set(other_actor->m_body->GetPosition(), other_actor->m_body->GetAngle());

    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        for (int edge_index = 0; edge_index < fixture->GetShape()->GetChildCount(); ++edge_index)
        {
            for (b2Fixture* other_fixture = other_actor->m_body->GetFixtureList(); other_fixture != nullptr; other_fixture = other_fixture->GetNext())
            {
                for (int other_edge_index = 0; other_edge_index < other_fixture->GetShape()->GetChildCount(); ++other_edge_index)
                {
                    if (b2TestOverlap(fixture->GetShape(), edge_index, other_fixture->GetShape(), other_edge_index, transform, other_transform))
                    {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

std::vector<float2> PhysicsActor::get_contact_list()
{
    std::vector<float2> contact_points;
    for (b2ContactEdge* edge = m_body->GetContactList(); edge; edge = edge->next)
    {
        if (edge->contact->IsTouching())
        {
            //...world manifold is helpful for getting locations
            b2WorldManifold world_manifold;
            edge->contact->GetWorldManifold(&world_manifold);

            int num_points = edge->contact->GetManifold()->pointCount;

            for (int i = 0; i < num_points; i++)
            {
                contact_points.push_back(float2(world_manifold.points[i].x * c_scale, world_manifold.points[i].y * c_scale));
            }
        }
    }
    return contact_points;
}

void PhysicsActor::add_contact_listener(ContactListener* listener)
{
    // store the pointer in userdata to be used by the ContactCaller
    m_body->GetUserData().pointer = ((uintptr_t)listener);
}

void PhysicsActor::remove_contact_listener(ContactListener*)
{
    // reset the pointer in userdata to be used by the ContactCaller
    m_body->GetUserData().pointer = 0;
}

ContactListener* PhysicsActor::get_contact_listener()
{
    return reinterpret_cast<ContactListener*>(m_body->GetUserData().pointer);
}

void PhysicsActor::set_collision_filter(b2Filter const& filter)
{
    for (b2Fixture* fixture = m_body->GetFixtureList(); fixture != nullptr; fixture = fixture->GetNext())
    {
        fixture->SetFilterData(filter);
    }
}

b2Filter PhysicsActor::get_collision_filter()
{
    return m_body->GetFixtureList()->GetFilterData();
}