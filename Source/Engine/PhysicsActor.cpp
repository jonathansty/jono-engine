#include "engine.pch.h" //for compiler

#include "GameEngine.h"
#include "PhysicsActor.h"

// http://www.iforce2d.net/b2dtut
// http://box2d.org/manual.pdf

PhysicsActor::PhysicsActor(float2 pos, double angle, BodyType body_type)
  : m_body_ptr(nullptr)
{
    set_body(pos, angle, body_type);
}

PhysicsActor::~PhysicsActor()
{
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        fixture_ptr->GetUserData().pointer = 0;
    }

    // remove the body from the scene
    (GameEngine::instance())->get_box2d_world()->DestroyBody(m_body_ptr);
    // from here, there can be a jump to GameEngine::EndContact !!
    m_body_ptr = nullptr;
}

void PhysicsActor::SetName(string const& name)
{
    m_name = name.c_str();
}

string PhysicsActor::GetName()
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

    m_body_ptr = (GameEngine::instance())->get_box2d_world()->CreateBody(&body_def);

    if (m_body_ptr == nullptr)
        return false;
    return true;
}

bool PhysicsActor::AddBoxShape(double width, double height, double restitution, double friction, double density)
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
    if (m_body_ptr->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture_ptr = m_body_ptr->CreateFixture(&fixture_def);
    if (fixture_ptr == nullptr)
        return false;
    apply_ghost(fixture_ptr);
    apply_trigger(fixture_ptr);
    return true;
}
bool PhysicsActor::AddBoxShapeWithOffset(double width, double height, float2 offset, double restitution, double friction, double density)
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
    if (m_body_ptr->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture_ptr = m_body_ptr->CreateFixture(&fixture_def);
    if (fixture_ptr == nullptr)
        return false;
    apply_ghost(fixture_ptr);
    apply_trigger(fixture_ptr);
    return true;
}

bool PhysicsActor::AddCircleShape(double radius, float2 offset, double restitution, double friction, double density)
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
    if (m_body_ptr->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture_ptr = m_body_ptr->CreateFixture(&fixture_def);
    if (fixture_ptr == nullptr)
        return false;
    apply_ghost(fixture_ptr);
    apply_trigger(fixture_ptr);
    return true;
}

bool PhysicsActor::AddPolygonShape(std::vector<float2> const& vertex_arr_ref, double restitution, double friction, double density)
{
    b2FixtureDef fixture_def;
    std::vector<b2Vec2> vec_arr;
    // scale to phyics units
    for (size_t i = 0; i < vertex_arr_ref.size(); i++)
    {
        vec_arr.push_back(b2Vec2((float)vertex_arr_ref[i].x / c_scale, (float)vertex_arr_ref[i].y / c_scale));
    }

    // pass array to the shape
    b2PolygonShape polygon_shape;
    polygon_shape.Set(vec_arr.data(), int32(vec_arr.size()));

    // Define the dynamic body fixture.
    fixture_def.shape = &polygon_shape;

    fixture_def.restitution = (float)restitution;
    // Set the box density to be non-zero, so it will be dynamic.
    if (m_body_ptr->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture_ptr = m_body_ptr->CreateFixture(&fixture_def);
    if (fixture_ptr == nullptr)
        return false;
    apply_ghost(fixture_ptr);
    apply_trigger(fixture_ptr);
    return true;
}

bool PhysicsActor::AddChainShape(std::vector<float2> const& vertex_arr_ref, bool closed, double restitution, double friction, double density)
{
    b2FixtureDef fixture_def;
    std::vector<b2Vec2> vec_arr;

    // seems that svg start vectex and end vertex are sometimes too close together or coincide,
    // causing a crash in Box2D -> remove the last element
    // check the distance between begin and end points, omit the end point
    int omit_last_vertex = 0;
    float2 v = vertex_arr_ref[0] - vertex_arr_ref[vertex_arr_ref.size() - 1];
    if (float(hlslpp::sqrt(hlslpp::dot(v, v))) < 0.1f)
    {
        omit_last_vertex = 1;
    }

    for (size_t i = 0; i < (vertex_arr_ref.size() - omit_last_vertex); i++)
    {
        vec_arr.push_back(b2Vec2((float)vertex_arr_ref[i].x / c_scale, (float)vertex_arr_ref[i].y / c_scale));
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
    if (m_body_ptr->GetType() == b2_dynamicBody)
        fixture_def.density = (float)density;
    else
        fixture_def.density = 0.0f;

    // Override the default friction.
    fixture_def.friction = (float)friction;

    // store this for contact information
    fixture_def.userData.pointer = (uintptr_t)this;

    // Add the shape to the body.
    b2Fixture* fixture_ptr = m_body_ptr->CreateFixture(&fixture_def);
    if (fixture_ptr == nullptr)
        return false;

    apply_ghost(fixture_ptr);
    apply_trigger(fixture_ptr);

    return true;
}

float2 PhysicsActor::GetPosition()
{
    b2Vec2 position = m_body_ptr->GetPosition();
    return float2(position.x, position.y) * c_scale;
}

void PhysicsActor::SetPosition(float2 const& position_ref)
{
    m_body_ptr->SetTransform(b2Vec2((float)(position_ref.x / c_scale), (float)(position_ref.y / c_scale)), m_body_ptr->GetAngle());
    m_body_ptr->SetAwake(true);
}

double PhysicsActor::GetAngle()
{
    float angle = m_body_ptr->GetAngle();
    return angle;
}

void PhysicsActor::SetAngle(double angle)
{
    m_body_ptr->SetTransform(m_body_ptr->GetPosition(), (float)angle);
    m_body_ptr->SetAwake(true);
}

void PhysicsActor::SetLinearVelocity(float2 const& velocity)
{
    float2 vel = velocity / c_scale;
    m_body_ptr->SetLinearVelocity(b2Vec2((float)velocity.x, (float)velocity.y));
    m_body_ptr->SetAwake(true);
}

float2 PhysicsActor::GetLinearVelocity()
{
    b2Vec2 v = m_body_ptr->GetLinearVelocity();
    return float2(v.x, v.y) * c_scale;
}

void PhysicsActor::SetAngularVelocity(double velocity)
{
    m_body_ptr->SetAngularVelocity((float)velocity);
    m_body_ptr->SetAwake(true);
}

double PhysicsActor::GetAngularVelocity()
{
    return m_body_ptr->GetAngularVelocity();
}

double PhysicsActor::GetMass()
{
    return m_body_ptr->GetMass() * c_scale;
}

void PhysicsActor::SetFixedRotation(bool fixed_rotation)
{
    m_body_ptr->SetFixedRotation(fixed_rotation);
}

bool PhysicsActor::IsFixedRotation()
{
    return m_body_ptr->IsFixedRotation();
}

void PhysicsActor::SetBullet(bool bullet)
{
    m_body_ptr->SetBullet(bullet);
}

void PhysicsActor::SetActive(bool active)
{
    m_body_ptr->SetEnabled(active);
}

void PhysicsActor::SetGravityScale(double scale)
{
    m_body_ptr->SetGravityScale((float)scale);
}

bool PhysicsActor::Raycast(float2 point1, float2 point2, float2& intersection_ref, float2& normal_ref, double& fraction_ref)
{
    point1 /= c_scale;
    point2 /= c_scale;
    b2Transform transform;
    // transform.SetIdentity();
    transform.Set(m_body_ptr->GetPosition(), m_body_ptr->GetAngle());
    b2RayCastInput input;
    input.p1.Set((float)point1.x, (float)point1.y);
    input.p2.Set((float)point2.x, (float)point2.y);
    input.maxFraction = 1.0f;
    b2RayCastOutput output{}, closest_output{};
    closest_output.fraction = 1; // start with end of line as p2
    // check every fixture of every body to find closest
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        // A child index is included for chain shapes because the ray cast will only	check a single edge at a time.
        for (int edge_index = 0; edge_index < fixture_ptr->GetShape()->GetChildCount(); ++edge_index)
        {
            bool hit = fixture_ptr->GetShape()->RayCast(&output, input, transform, edge_index);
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
        intersection_ref = float2(hit_point.x, hit_point.y) * c_scale;
        normal_ref = float2(output.normal.x, output.normal.y);
        fraction_ref = output.fraction;
        return true;
    }
    // no intersection
    return false;
}

void PhysicsActor::ApplyForce(float2 force, float2 offset_point)
{
    force /= (c_scale * c_scale);
    if (offset_point.x == 0 && offset_point.y == 0)
    {
        m_body_ptr->ApplyForceToCenter(b2Vec2((float)force.x, (float)force.y), true);
    }
    else
    {
        b2Vec2 p = m_body_ptr->GetWorldPoint(b2Vec2((float)offset_point.x / c_scale, (float)offset_point.y / c_scale));
        m_body_ptr->ApplyForce(b2Vec2((float)force.x, (float)force.y), p, true);
    }
}

void PhysicsActor::ApplyTorque(double torque)
{
    torque /= (c_scale * c_scale);
    m_body_ptr->ApplyTorque((float)torque, true);
}

void PhysicsActor::ApplyLinearImpulse(float2 impulse, float2 offset_point)
{
    impulse /= (c_scale * c_scale);
    b2Vec2 p = m_body_ptr->GetWorldPoint(b2Vec2((float)offset_point.x / c_scale, (float)offset_point.y / c_scale));
    m_body_ptr->ApplyLinearImpulse(b2Vec2((float)impulse.x, (float)impulse.y), p, true);
}

void PhysicsActor::ApplyAngularImpulse(double impulse)
{
    impulse /= (c_scale * c_scale);
    m_body_ptr->ApplyAngularImpulse((float)impulse, true);
}
void PhysicsActor::SetFriction(double friction)
{
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        if (friction > 0)
        {
            fixture_ptr->SetFriction((float)friction);
        }
    }
}
double PhysicsActor::GetFriction()
{
    double friction = 0;
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        friction = fixture_ptr->GetFriction();
    }
    return friction;
}
void PhysicsActor::SetTrigger(bool trigger)
{
    m_b_trigger = trigger;
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        apply_trigger(fixture_ptr);
    }
}

void PhysicsActor::apply_trigger(b2Fixture* fixture_ptr)
{
    fixture_ptr->SetSensor(m_b_trigger);
}

void PhysicsActor::SetGhost(bool ghost)
{
    m_b_ghost = ghost;

    // apply the setting to all fixtures
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        apply_ghost(fixture_ptr);
    }
}

void PhysicsActor::apply_ghost(b2Fixture* fixture_ptr)
{
    if (m_b_ghost)
    {
        b2Filter filter;
        filter.maskBits = 0;
        fixture_ptr->SetFilterData(filter);
    }
    else
    {
        b2Filter filter;
        filter.maskBits = 0xFFFF;
        fixture_ptr->SetFilterData(filter);
    }
}

bool PhysicsActor::IsPointInActor(float2 const& point_ref)
{
    bool hit = false;
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr && !hit; fixture_ptr = fixture_ptr->GetNext())
    {
        hit = fixture_ptr->TestPoint(b2Vec2((float)point_ref.x / c_scale, (float)point_ref.y / c_scale));
    }
    return hit;
}

bool PhysicsActor::IsPointInActor(POINT const& point_ref)
{
    bool hit = false;
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr && !hit; fixture_ptr = fixture_ptr->GetNext())
    {
        hit = fixture_ptr->TestPoint(b2Vec2((float)point_ref.x / c_scale, (float)point_ref.y / c_scale));
    }
    return hit;
}

bool PhysicsActor::IsOverlapping(PhysicsActor* other_actor)
{
    b2Transform transform;
    transform.Set(m_body_ptr->GetPosition(), m_body_ptr->GetAngle());
    b2Transform other_transform;
    other_transform.Set(other_actor->m_body_ptr->GetPosition(), other_actor->m_body_ptr->GetAngle());

    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        for (int edge_index = 0; edge_index < fixture_ptr->GetShape()->GetChildCount(); ++edge_index)
        {
            for (b2Fixture* other_fixture_ptr = other_actor->m_body_ptr->GetFixtureList(); other_fixture_ptr != nullptr; other_fixture_ptr = other_fixture_ptr->GetNext())
            {
                for (int other_edge_index = 0; other_edge_index < other_fixture_ptr->GetShape()->GetChildCount(); ++other_edge_index)
                {
                    if (b2TestOverlap(fixture_ptr->GetShape(), edge_index, other_fixture_ptr->GetShape(), other_edge_index, transform, other_transform))
                    {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

std::vector<float2> PhysicsActor::GetContactList()
{
    std::vector<float2> contact_points;
    for (b2ContactEdge* edge_ptr = m_body_ptr->GetContactList(); edge_ptr; edge_ptr = edge_ptr->next)
    {
        if (edge_ptr->contact->IsTouching())
        {
            //...world manifold is helpful for getting locations
            b2WorldManifold world_manifold;
            edge_ptr->contact->GetWorldManifold(&world_manifold);

            int num_points = edge_ptr->contact->GetManifold()->pointCount;

            for (int i = 0; i < num_points; i++)
            {
                contact_points.push_back(float2(world_manifold.points[i].x * c_scale, world_manifold.points[i].y * c_scale));
            }
        }
    }
    return contact_points;
}

void PhysicsActor::AddContactListener(ContactListener* listener_ptr)
{
    // store the pointer in userdata to be used by the ContactCaller
    m_body_ptr->GetUserData().pointer = ((uintptr_t)listener_ptr);
}

void PhysicsActor::RemoveContactListener(ContactListener*)
{
    // reset the pointer in userdata to be used by the ContactCaller
    m_body_ptr->GetUserData().pointer = 0;
}

ContactListener* PhysicsActor::GetContactListener()
{
    return reinterpret_cast<ContactListener*>(m_body_ptr->GetUserData().pointer);
}

void PhysicsActor::SetCollisionFilter(b2Filter const& filter_ref)
{
    for (b2Fixture* fixture_ptr = m_body_ptr->GetFixtureList(); fixture_ptr != nullptr; fixture_ptr = fixture_ptr->GetNext())
    {
        fixture_ptr->SetFilterData(filter_ref);
    }
}

b2Filter PhysicsActor::GetCollisionFilter()
{
    return m_body_ptr->GetFixtureList()->GetFilterData();
}