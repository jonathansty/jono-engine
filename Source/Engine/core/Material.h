#pragma once
#include "graphics/ShaderTypes.h"
#include "graphics/ConstantBuffer.h"
#include "graphics/Graphics.h"
#include "graphics/Shader.h"
#include "Graphics/VertexLayout.h"
#include "core/TextureResource.h"

namespace Graphics
{
using ShaderRef = std::shared_ptr<class Shader>;

class Shader;
class Renderer;
struct ViewParams;
} // namespace Graphics

struct ParameterInfo
{
    std::size_t offset = 0; // Offset into buffer data
    std::size_t size = 0; // Size in float slots (not bytes)
};

struct IMaterialObject
{
    virtual ~IMaterialObject() = default;

    virtual void apply(RenderContext& ctx, GraphicsResourceHandle vertex_layout, VertexLayoutFlags flags, Graphics::ViewParams const& params) const = 0;

    virtual u32 get_texture_count() const = 0;
    virtual u32 get_slot(Identifier64 const& slot_id) const = 0;
    virtual void get_texture_views(std::vector<GraphicsResourceHandle>& views) const = 0;
    virtual ConstantBufferRef const& get_cb() const = 0;
    virtual std::vector<u8> const& get_param_data() const = 0;
    virtual bool is_double_sided() const = 0;

    virtual Graphics::ShaderRef const& get_vertex_shader() const = 0;
    virtual Graphics::ShaderRef const& get_pixel_shader() const = 0;
    virtual Graphics::ShaderRef const& get_debug_pixel_shader() const = 0;

    virtual ParameterInfo const* find_parameter(Identifier64 const& id) const = 0;
};

class Material final : public IMaterialObject
{
public:
    Material();

    ~Material() override = default;

    struct alignas(16) ConstantBufferData
    {
        Shaders::float3 albedo;
        f32 roughness;
        f32 metalness;
        f32 padding[3];
    };

    static std::unique_ptr<Material> create(Graphics::ShaderRef const& vertex_shader, Graphics::ShaderRef const& pixel_shader, u32 initial_data_size, void* initial_data = nullptr);

    static std::unique_ptr<Material> load(std::string const& path);

    bool is_double_sided() const override { return m_double_sided; }

    GraphicsResourceHandle get_input_layout() const;

    Graphics::ShaderRef const& get_vertex_shader() const override { return m_vertex_shader; }
    Graphics::ShaderRef const& get_pixel_shader() const override { return m_pixel_shader; }
    Graphics::ShaderRef const& get_debug_pixel_shader() const override { return m_debug_pixel_shader; }

    void get_texture_views(std::vector<GraphicsResourceHandle>& views) const override;

    ConstantBufferRef const& get_cb() const override { return m_material_cb; }

    u32 get_slot(Identifier64 const& slot_id) const override
    {
        if (auto it = m_texture_slot_mapping.find(slot_id); it != m_texture_slot_mapping.end())
        {
            return it->second;
        }

        return static_cast<u32>(-1);
    }

    void set_texture(u32 slot, TextureHandle const& resource) { m_textures[slot] = resource; }

    u32 get_texture_count() const override;

    std::vector<u8> const& get_param_data() const override;

    ParameterInfo const* find_parameter(Identifier64 const& id) const override;

    // #TODO: Move apply out of material and only query the material for data needed for rendering
    void apply(RenderContext& ctx, GraphicsResourceHandle vertex_layout, VertexLayoutFlags flags, Graphics::ViewParams const& params) const override;

private:
    bool m_double_sided = false;

    ConstantBufferRef m_material_cb;

    Graphics::ShaderRef m_vertex_shader;
    Graphics::ShaderRef m_pixel_shader;
    Graphics::ShaderRef m_debug_pixel_shader;

    std::vector<u8> m_param_data;

    std::vector<TextureHandle> m_textures;
    std::unordered_map<Identifier64, u32> m_texture_slot_mapping;
    std::unordered_map<Identifier64, ParameterInfo> m_parameters;

    friend class MaterialHandle;
    friend class MaterialInstance;
};

class ENGINE_API MaterialInstance final : public IMaterialObject
{
public:
    MaterialInstance(std::shared_ptr<MaterialHandle const> const& base_material);
    MaterialInstance();

    ~MaterialInstance() override;

    void bind(IMaterialObject const* obj);

    void apply(RenderContext& ctx, GraphicsResourceHandle vertex_layout, VertexLayoutFlags flags, Graphics::ViewParams const& params) const override;

    u32 get_slot(Identifier64 const& slot_id) const override;

    void set_texture(u32 slot, std::shared_ptr<TextureHandle> const& resource);
    void set_texture(Identifier64 const& slot_id, std::shared_ptr<TextureHandle> const& tex);

    void set_param_float(Identifier64 const& parameter_id, f32 value);
    void set_param_float3(Identifier64 const& parameter_id, float3 value);

    void update();

    void get_texture_views(std::vector<GraphicsResourceHandle>& views) const override;

    Graphics::ShaderRef const& get_vertex_shader() const override { return get_material_obj()->get_vertex_shader(); }
    Graphics::ShaderRef const& get_pixel_shader() const override { return get_material_obj()->get_pixel_shader(); }
    Graphics::ShaderRef const& get_debug_pixel_shader() const override { return get_material_obj()->get_debug_pixel_shader(); }

    ConstantBufferRef const& get_cb() const override;

    Material const* get_material() const;

    bool is_double_sided() const override;
    u32 get_texture_count() const override;
    std::vector<u8> const& get_param_data() const override;
    ParameterInfo const* find_parameter(Identifier64 const& id) const override;

    template <typename T>
    struct TParameter
    {
        Identifier64 hash;
        T value;
    };
    using FloatParameter = TParameter<f32>;
    using Float2Parameter = TParameter<float2>;
    using Float3Parameter = TParameter<float3>;
    using Float4Parameter = TParameter<float4>;

private:
    IMaterialObject const* get_material_obj() const;

    IMaterialObject const* m_obj = nullptr;
    std::shared_ptr<MaterialHandle const> m_resource;

    template <typename ParamType>
    using ParameterCollection = std::vector<TParameter<ParamType>>;
    ParameterCollection<f32> m_float_parameters;
    ParameterCollection<float3> m_float3_parameters;

    bool m_has_overridden_parameters = false;
    bool m_needs_flush = false;
    std::vector<u8> m_material_data;

    std::vector<std::shared_ptr<TextureHandle>> m_textures;
    ConstantBufferRef m_instance_cb;
};
