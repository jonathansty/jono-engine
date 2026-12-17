#pragma once

#include "Graphics.h"
#include "ConstantBuffer.h"
#include "core/ModelResource.h"
#include "shaders/CommonShared.h"

#include <span>

using RenderWorldRef = std::shared_ptr<class RenderWorld>;
using RenderWorldInstanceRef = std::shared_ptr<class RenderWorldInstance>;
using RenderWorldCameraRef = std::shared_ptr<class RenderWorldCamera>;
using RenderWorldLightRef = std::shared_ptr<class RenderWorldLight>;

// One material parameter override on an instance, copied by value into the render frame.
// The graphics thread applies these to its own MaterialInstance, so it never touches main-thread material objects.
struct MaterialParamOverride
{
    float4 value;
    u64 parameter = 0; // Identifier64 hash of the parameter name
    u32 material_index = 0; // Material slot on the model
    u32 component_count = 0; // 1 (float) or 3 (float3)
};

// Render world 'model' instance. Main thread only: the renderer reads a per-frame snapshot of it (see RenderFrame),
// and keeps its own per-instance state (finalised materials, ...) keyed by m_object_id.
class ENGINE_API RenderWorldInstance final
{
public:
    RenderWorldInstance(float4x4 const& transform);
    ~RenderWorldInstance();

    RenderWorldInstance(RenderWorldInstance const&) = delete;
    RenderWorldInstance& operator=(RenderWorldInstance const&) = delete;

    // Material parameter overrides for one material slot of the model. They replace earlier values for the same parameter.
    void set_material_param(u32 material_index, Identifier64 const& parameter, f32 value);
    void set_material_param(u32 material_index, Identifier64 const& parameter, float3 value);

    std::span<MaterialParamOverride const> get_material_params() const { return m_material_params; }

    // Bumped on every change to the material parameters, so the renderer only re-applies them when they change
    u32 get_material_params_version() const { return m_material_params_version; }

    float4x4 m_transform;

    // Unique id written by the object id pass for mouse picking. Assigned by RenderWorld::create_instance.
    // Shared by every draw (mesh) generated from this instance. c_invalid_object_id means "not pickable".
    static constexpr u32 c_invalid_object_id = 0;
    u32 m_object_id = c_invalid_object_id;

    // Reference to a model
    std::shared_ptr<ModelHandle> m_model;

private:
    void set_material_param(MaterialParamOverride const& param);

    std::vector<MaterialParamOverride> m_material_params;
    u32 m_material_params_version = 0;

    friend class RenderWorld;
};

class ENGINE_API RenderWorldCamera
{
public:
    enum class Projection
    {
        Orthographic,
        Perspective
    };

    struct CameraSettings
    {
        f32 aspect;
        f32 fov;
        f32 width;
        f32 height;
        f32 near_clip;
        f32 far_clip;
        Projection projection_type;
        bool reverse_z;
    };

    RenderWorldCamera();
    RenderWorldCamera(RenderWorldCamera const& rhs);

    RenderWorldCamera& operator=(RenderWorldCamera const& rhs)
    {
        m_dirty = true;
        m_proj = rhs.m_proj;
        m_world = rhs.m_world;
        m_view = rhs.m_view;
        m_settings = rhs.m_settings;

        return *this;
    }

    // Trivially destructible on purpose: cameras are copied into the per-frame arena (see RenderFrame)
    ~RenderWorldCamera() = default;

    // Retrieve the projection
    float4x4 const& get_proj() const
    {
        update();
        return m_proj;
    }

    // Retrieve the view
    float4x4 const& get_view() const
    {
        update();
        return m_view;
    }

    float4x4 const& get_world() const
    {
        update();
        return m_world;
    }

    float4x4 const& get_vp() const
    {
        update();
        return m_vp;
    }

    float4 get_view_direction() const
    {
        float4 world_fwd{ 0.0f, 0.0f, 1.0f, 0.0f };
        return mul(get_view(), world_fwd);
    }

    float3 get_position() const
    {
        return float3(m_world.f32_128_3[0], m_world.f32_128_3[1], m_world.f32_128_3[2]);
    }

    void set_settings(CameraSettings const& settings)
    {
        m_settings = settings;
        m_dirty = true;
    }
    void set_aspect(f32 aspect);

    void set_view(float4x4 view)
    {
        m_view = view;
        m_world = hlslpp::inverse(view);
        m_dirty = true;
    }
    void set_world(float4x4 world)
    {
        m_world = world;
        m_view = hlslpp::inverse(world);
        m_dirty = true;
    }

    void update() const;

    f32 get_near() const { return m_settings.near_clip; }
    f32 get_far() const { return m_settings.far_clip; }
    f32 get_aspect() const { return m_settings.aspect; }

    f32 get_horizontal_fov() const
    {
        f32 aspect = m_settings.aspect;
        f32 fov = float1(m_settings.fov);
        return float1(2.0f * atan(tan(fov / 2.0f) * aspect));
    }

    f32 get_vertical_fov() const
    {
        return m_settings.fov;
    }

protected:
    float4x4 m_view;
    float4x4 m_world;

    mutable bool m_dirty = true;
    mutable CameraSettings m_settings{};

    // Cache
    mutable float4x4 m_proj;
    mutable float4x4 m_vp;

    friend class RenderWorld;
};

struct CascadeInfo
{
    float3 center;
    float4x4 view;
    float4x4 proj;
    float4x4 vp;

    // World-space size of one shadow map texel for this cascade. The shadow bias is expressed in texels, so it
    // scales with the cascade's resolution instead of being one constant for every cascade.
    f32 texel_world_size = 0.0f;
};

class ENGINE_API RenderWorldLight final : public RenderWorldCamera
{
public:
    enum class LightType
    {
        Directional,
        Spot,
        Point
    };

    RenderWorldLight(LightType type);
    RenderWorldLight(RenderWorldLight const& light);
    RenderWorldLight& operator=(RenderWorldLight const&) = delete;
    ~RenderWorldLight() = default;

    bool is_directional() const { return m_type == LightType::Directional; }
    bool is_spot() const { return m_type == LightType::Spot; }
    LightType get_type() const { return m_type; }

    f32 get_range() const { return m_range; }
    float3 get_colour() const { return m_colour; }
    bool get_casts_shadow() const { return m_shadow_settings.casts_shadow; }
    f32 get_cone_angle() const { return m_cone_angle; }
    f32 get_outer_cone_angle() const { return m_outer_cone_angle; }

    void set_colour(float3 colour) { m_colour = colour; }
    void set_casts_shadow(bool cast) { m_shadow_settings.casts_shadow = cast; }
    void set_range(f32 range) { m_range = range; }
    void set_cone_angle(f32 cone_angle) { m_cone_angle = cone_angle; }
    void set_outer_cone_angle(f32 outer_cone_angle) { m_outer_cone_angle = outer_cone_angle; }

    CascadeInfo const& get_cascade(u32 idx) const
    {
        ASSERT(idx < MAX_CASCADES);
        return m_cascade[idx];
    }

    void update_cascades(std::span<CascadeInfo const> cascades)
    {
        ASSERT(cascades.size() <= MAX_CASCADES);
        std::copy(cascades.begin(), cascades.end(), m_cascade.begin());
    }

private:
    struct ShadowSettings
    {
        bool casts_shadow = false;
    };

    ShadowSettings m_shadow_settings;

    // Only used for directional lights. A fixed array (not a vector) so lights stay trivially destructible
    // and can be copied into the per-frame arena.
    std::array<CascadeInfo, MAX_CASCADES> m_cascade{};

    LightType m_type;
    float3 m_colour;
    f32 m_range = 0.0f;
    f32 m_cone_angle = 0.0f;
    f32 m_outer_cone_angle = 0.0f;
};

class ENGINE_API RenderWorld final
{
public:
    using InstanceCollection = std::vector<std::shared_ptr<RenderWorldInstance>>;
    using CameraCollection = std::vector<std::shared_ptr<RenderWorldCamera>>;
    using LightCollection = std::vector<std::shared_ptr<RenderWorldLight>>;

    RenderWorld() = default;
    ~RenderWorld() = default;

    // The graphics thread never gets a copy of the world: it renders a RenderFrame snapshot built in GraphicsThread::sync
    RenderWorld(RenderWorld const&) = delete;
    RenderWorld& operator=(RenderWorld const&) = delete;

    static constexpr u32 c_instance_reserve = 512;
    static constexpr u32 c_light_reserve = 10;
    static constexpr u32 c_camera_reserve = 1;

    // Initializes the render world to reserve space for N amount of data (See constants above)
    void init();
    void clear();

    // Getters to retrieve all collections
    InstanceCollection const& get_instances() const { return m_instances; }
    LightCollection const& get_lights() const { return m_lights; }
    CameraCollection const& get_cameras() const { return m_cameras; }

    // Retrieve individual objects for access
    std::shared_ptr<RenderWorldCamera> const& get_camera(u32 idx) const { return m_cameras[idx]; }
    std::shared_ptr<RenderWorldLight> const& get_light(u32 idx) const { return m_lights[idx]; }

    // Create render world objects
    std::shared_ptr<RenderWorldInstance> create_instance(float4x4 transform, std::string const& mesh);
    std::shared_ptr<RenderWorldCamera> create_camera();
    std::shared_ptr<RenderWorldLight> create_light(RenderWorldLight::LightType type);

    void remove_instance(std::shared_ptr<RenderWorldInstance> const& instance);
    void remove_light(std::shared_ptr<RenderWorldLight> const& light);

    // Returns the current active view camera
    std::shared_ptr<RenderWorldCamera> get_view_camera() const;

    // Updates the current active view camera based on the index in the list
    void set_active_camera(u32 idx) { m_active_camera = idx; }
    u32 get_active_camera() const { return m_active_camera; }

    // Hands over everything removed from the world since the last call. A render frame built before the removal may still
    // point into these objects (models, ...), so the caller keeps them alive until that frame has been rendered.
    void take_pending_releases(std::vector<std::shared_ptr<void>>& out);

    // Locks instances, cameras and lights together, for reading all of them as one consistent snapshot
    [[nodiscard]] std::scoped_lock<std::mutex, std::mutex, std::mutex> lock_all() { return std::scoped_lock{ m_instance_cs, m_camera_cs, m_lights_cs }; }

private:
    u32 m_active_camera = 0;

    // Removed instances, kept alive until the frames that may still reference them are done. Guarded by m_instance_cs.
    std::vector<std::shared_ptr<void>> m_pending_releases;

    std::mutex m_instance_cs;
    InstanceCollection m_instances;

    // Monotonic so an id is never reused while a delayed pick result may still refer to it. Guarded by m_instance_cs.
    u32 m_next_object_id = RenderWorldInstance::c_invalid_object_id + 1;

    std::mutex m_camera_cs;
    CameraCollection m_cameras;

    std::mutex m_lights_cs;
    LightCollection m_lights;
};
