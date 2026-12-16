#include "engine.pch.h"
#include "SceneManager.h"

#include "GameEngine.h"
#include "core/Logging.h"
#include "core/Math.h"
#include "core/PlatformIO.h"
#include "framework/CoreComponents.h"
#include "framework/Entity.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <ryml_all.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <charconv>
#include <unordered_map>

namespace
{

std::string to_std_string(ryml::csubstr s)
{
    return std::string(s.data(), s.len);
}

bool parse_u64_hex_or_dec(ryml::csubstr s, u64& out_val)
{
    if (s.len == 0)
    {
        return false;
    }

    char const* begin = s.data();
    char const* end = s.data() + s.len;
    int base = 10;
    if (s.len > 2 && begin[0] == '0' && (begin[1] == 'x' || begin[1] == 'X'))
    {
        begin += 2;
        base = 16;
    }

    auto [ptr, ec] = std::from_chars(begin, end, out_val, base);
    return ec == std::errc{};
}

bool parse_float_seq(ryml::ConstNodeRef node, f32* out, std::size_t count)
{
    if (!node.is_seq() || node.num_children() < count)
    {
        return false;
    }
    for (std::size_t i = 0; i < count; ++i)
    {
        node[i] >> out[i];
    }
    return true;
}

bool parse_csv_floats(ryml::csubstr s, f32* out, std::size_t count)
{
    std::string str = to_std_string(s);
    std::vector<std::string_view> parts;
    Helpers::split_string(str, ",", parts);
    if (parts.size() < count)
    {
        return false;
    }
    for (std::size_t i = 0; i < count; ++i)
    {
        out[i] = static_cast<f32>(std::atof(std::string(parts[i]).c_str()));
    }
    return true;
}

u64 combine_scoped_id(u64 scope_seed, u64 local_id)
{
    if (scope_seed == 0)
    {
        return local_id;
    }
    u64 h = Hash::fnv1a(scope_seed, 0);
    return Hash::fnv1a(local_id, static_cast<u32>(h));
}

void read_component_fields_from_yaml(ryml::ConstNodeRef comp_node, Framework::Component* comp)
{
    if (!comp || !comp_node.is_map())
    {
        return;
    }

    TypeMetaData const* meta = comp->get_type();
    if (!meta)
    {
        return;
    }

    meta->for_each_field(
        [comp_node, comp](FieldMetaData const& field)
        {
            ryml::csubstr key(field.name, std::strlen(field.name));
            if (!comp_node.has_child(key))
            {
                return;
            }

            ryml::ConstNodeRef val_node = comp_node[key];
            void* ptr = field.get_ptr(comp);

            switch (field.type)
            {
                case FieldType::Bool:
                {
                    bool v = false;
                    val_node >> v;
                    *static_cast<bool*>(ptr) = v;
                    break;
                }
                case FieldType::S32:
                {
                    s32 v = 0;
                    val_node >> v;
                    *static_cast<s32*>(ptr) = v;
                    break;
                }
                case FieldType::U32:
                case FieldType::Enum:
                {
                    if (field.size == sizeof(u32))
                    {
                        u32 v = 0;
                        val_node >> v;
                        *static_cast<u32*>(ptr) = v;
                    }
                    break;
                }
                case FieldType::S64:
                {
                    s64 v = 0;
                    val_node >> v;
                    *static_cast<s64*>(ptr) = v;
                    break;
                }
                case FieldType::U64:
                {
                    u64 v = 0;
                    if (parse_u64_hex_or_dec(val_node.val(), v))
                    {
                        *static_cast<u64*>(ptr) = v;
                    }
                    break;
                }
                case FieldType::F32:
                {
                    f32 v = 0.0f;
                    val_node >> v;
                    *static_cast<f32*>(ptr) = v;
                    break;
                }
                case FieldType::F64:
                {
                    f64 v = 0.0;
                    val_node >> v;
                    *static_cast<f64*>(ptr) = v;
                    break;
                }
                case FieldType::String:
                {
                    *static_cast<std::string*>(ptr) = to_std_string(val_node.val());
                    break;
                }
                case FieldType::Float2:
                {
                    f32 v[2]{};
                    if (parse_float_seq(val_node, v, 2))
                    {
                        hlslpp::load(*static_cast<hlslpp::float2*>(ptr), v);
                    }
                    break;
                }
                case FieldType::Float3:
                {
                    f32 v[3]{};
                    if (parse_float_seq(val_node, v, 3))
                    {
                        hlslpp::load(*static_cast<hlslpp::float3*>(ptr), v);
                    }
                    break;
                }
                case FieldType::Float4:
                {
                    f32 v[4]{};
                    if (parse_float_seq(val_node, v, 4))
                    {
                        hlslpp::load(*static_cast<hlslpp::float4*>(ptr), v);
                    }
                    break;
                }
                default:
                    break;
            }
        },
        true);
}

void write_component_fields_to_yaml(ryml::Tree& tree, ryml::NodeRef comp_node, Framework::Component const* comp)
{
    if (!comp)
    {
        return;
    }

    TypeMetaData const* meta = comp->get_type();
    if (!meta)
    {
        return;
    }

    comp_node |= ryml::MAP;
    comp_node["type"] << ryml::to_csubstr(meta->m_path);

    meta->for_each_field(
        [comp_node, comp](FieldMetaData const& field) mutable
        {
            ryml::csubstr const key = ryml::to_csubstr(field.name);
            ryml::NodeRef dst = comp_node[key];
            void const* ptr = field.get_ptr(comp);

            switch (field.type)
            {
                case FieldType::Bool:
                    dst << (*static_cast<bool const*>(ptr) ? "true" : "false");
                    break;
                case FieldType::S32:
                    dst << *static_cast<s32 const*>(ptr);
                    break;
                case FieldType::U32:
                case FieldType::Enum:
                    if (field.size == sizeof(u32))
                    {
                        dst << *static_cast<u32 const*>(ptr);
                    }
                    break;
                case FieldType::S64:
                    dst << *static_cast<s64 const*>(ptr);
                    break;
                case FieldType::U64:
                    dst << *static_cast<u64 const*>(ptr);
                    break;
                case FieldType::F32:
                    dst << *static_cast<f32 const*>(ptr);
                    break;
                case FieldType::F64:
                    dst << *static_cast<f64 const*>(ptr);
                    break;
                case FieldType::String:
                {
                    std::string const& str = *static_cast<std::string const*>(ptr);
                    dst << ryml::csubstr(str.data(), str.size());
                    dst |= ryml::VAL_DQUO;
                    break;
                }
                case FieldType::Float2:
                {
                    f32 v[4]{};
                    hlslpp::store(*static_cast<hlslpp::float2 const*>(ptr), v);
                    dst |= ryml::SEQ | ryml::FLOW_SL;
                    dst.append_child() << v[0];
                    dst.append_child() << v[1];
                    break;
                }
                case FieldType::Float3:
                {
                    f32 v[4]{};
                    hlslpp::store(*static_cast<hlslpp::float3 const*>(ptr), v);
                    dst |= ryml::SEQ | ryml::FLOW_SL;
                    dst.append_child() << v[0];
                    dst.append_child() << v[1];
                    dst.append_child() << v[2];
                    break;
                }
                case FieldType::Float4:
                {
                    f32 v[4]{};
                    hlslpp::store(*static_cast<hlslpp::float4 const*>(ptr), v);
                    dst |= ryml::SEQ | ryml::FLOW_SL;
                    dst.append_child() << v[0];
                    dst.append_child() << v[1];
                    dst.append_child() << v[2];
                    dst.append_child() << v[3];
                    break;
                }
                default:
                    break;
            }
        },
        true);
}

void write_entity_recursive(ryml::Tree& tree, ryml::NodeRef entities_seq, Framework::EntityHandle handle, u64 parent_id)
{
    if (!handle.is_valid())
    {
        return;
    }

    Framework::Entity const* ent = handle.get();
    ryml::NodeRef ent_node = entities_seq.append_child();
    ent_node |= ryml::MAP;

    std::string const id_str = fmt::format("0x{:016x}", ent->get_id().get_hash());
    ent_node["id"] << ryml::csubstr(id_str.data(), id_str.size());

    std::string const name_str = ent->get_name() ? ent->get_name() : "";
    ent_node["name"] << ryml::csubstr(name_str.data(), name_str.size());
    ent_node["name"] |= ryml::VAL_DQUO;

    if (parent_id != 0)
    {
        std::string const parent_str = fmt::format("0x{:016x}", parent_id);
        ent_node["parent"] << ryml::csubstr(parent_str.data(), parent_str.size());
    }

    f32 pos[4]{};
    hlslpp::store(ent->get_local_position(), pos);
    ryml::NodeRef pos_node = ent_node["position"];
    pos_node |= ryml::SEQ | ryml::FLOW_SL;
    pos_node.append_child() << pos[0];
    pos_node.append_child() << pos[1];
    pos_node.append_child() << pos[2];

    hlslpp::quaternion const& q = ent->get_rotation();
    ryml::NodeRef rot_node = ent_node["rotation"];
    rot_node |= ryml::SEQ | ryml::FLOW_SL;
    rot_node.append_child() << static_cast<f32>(q.x);
    rot_node.append_child() << static_cast<f32>(q.y);
    rot_node.append_child() << static_cast<f32>(q.z);
    rot_node.append_child() << static_cast<f32>(q.w);

    f32 scale[4]{};
    hlslpp::store(ent->get_local_scale(), scale);
    ryml::NodeRef scale_node = ent_node["scale"];
    scale_node |= ryml::SEQ | ryml::FLOW_SL;
    scale_node.append_child() << scale[0];
    scale_node.append_child() << scale[1];
    scale_node.append_child() << scale[2];

    std::vector<Framework::Component*> const comps = ent->get_components();
    if (!comps.empty())
    {
        ryml::NodeRef comps_seq = ent_node["components"];
        comps_seq |= ryml::SEQ;
        for (Framework::Component const* comp : comps)
        {
            if (comp && comp->get_type())
            {
                write_component_fields_to_yaml(tree, comps_seq.append_child(), comp);
            }
        }
    }

    for (Framework::EntityHandle child : ent->get_children())
    {
        write_entity_recursive(tree, entities_seq, child, ent->get_id().get_hash());
    }
}

} // namespace

SceneManager::SceneManager(std::shared_ptr<Framework::World> world, std::shared_ptr<RenderWorld> render_world)
  : m_world(std::move(world))
  , m_render_world(std::move(render_world))
{
}

void SceneManager::new_scene(std::string const& name)
{
    m_current_scene_path.clear();
    m_scene_name = name;
    m_dirty = false;

    if (m_world)
    {
        m_world->clear();
    }
    if (m_render_world)
    {
        m_render_world->clear();
    }
}

bool SceneManager::reload_scene()
{
    if (m_current_scene_path.empty())
    {
        return false;
    }
    std::string const path_copy = m_current_scene_path;
    return load_scene(path_copy);
}

bool SceneManager::load_scene(std::string const& path)
{
    if (!m_world || !m_render_world)
    {
        return false;
    }

    IO::IPlatformIORef const& io = IO::get();
    if (!io || !io->exists(path.c_str()))
    {
        LOG_ERROR(IO, "SceneManager::load_scene: file does not exist: {}", path);
        return false;
    }

    m_world->clear();
    m_render_world->clear();
    m_current_scene_path = path;
    auto const u8_stem = std::filesystem::path(path).stem().u8string();
    m_scene_name = std::string(u8_stem.begin(), u8_stem.end());
    m_dirty = false;

    std::unordered_set<std::string> active_load_stack;
    bool const ok = load_scene_into_parent(path, m_world->get_root(), 0, active_load_stack);
    if (ok)
    {
        LOG_INFO(System, "SceneManager: Loaded scene '{}'", path);
    }
    return ok;
}

Framework::EntityHandle SceneManager::insert_nested_scene(std::string const& path, Framework::EntityHandle parent_handle)
{
    if (!m_world || !m_render_world)
    {
        return {};
    }

    IO::IPlatformIORef const& io = IO::get();
    if (!io || !io->exists(path.c_str()))
    {
        LOG_ERROR(IO, "SceneManager::insert_nested_scene: file does not exist: {}", path);
        return {};
    }

    std::unordered_set<std::string> active_load_stack;
    if (!m_current_scene_path.empty())
    {
        active_load_stack.insert(io->resolve_path(m_current_scene_path));
    }

    Framework::EntityHandle const target_parent = parent_handle.is_valid() ? parent_handle : m_world->get_root();
    Framework::EntityHandle container = m_world->create_entity();
    auto const u8_stem = std::filesystem::path(path).stem().u8string();
    std::string const stem(u8_stem.begin(), u8_stem.end());
    container->set_name(stem.empty() ? "NestedScene" : stem);
    m_world->attach_to(target_parent, container);

    u64 const scope_seed = container->get_id().get_hash();
    if (!load_scene_into_parent(path, container, scope_seed, active_load_stack))
    {
        m_world->remove_entity(container);
        return {};
    }

    m_dirty = true;
    LOG_INFO(System, "SceneManager: Inserted nested scene '{}'", path);
    return container;
}

bool SceneManager::load_scene_into_parent(
    std::string const& path,
    Framework::EntityHandle parent_handle,
    u64 scope_seed,
    std::unordered_set<std::string>& active_load_stack)
{
    IO::IPlatformIORef const& io = IO::get();
    if (!io)
    {
        return false;
    }

    std::string const resolved = io->resolve_path(path);
    if (!active_load_stack.insert(resolved).second)
    {
        LOG_ERROR(IO, "SceneManager: Cyclic nested scene detected: '{}'", path);
        return false;
    }

    IO::IFileRef file = io->open_file(resolved.c_str(), IO::Mode::Read, true);
    if (!file)
    {
        active_load_stack.erase(resolved);
        LOG_ERROR(IO, "SceneManager: Failed to open scene file: '{}'", resolved);
        return false;
    }

    u64 const file_size = file->get_size();
    std::vector<char> buffer(static_cast<std::size_t>(file_size));
    if (file_size > 0)
    {
        file->read(buffer.data(), static_cast<u32>(file_size));
    }

    bool ok = parse_scene_buffer(buffer, parent_handle, scope_seed, active_load_stack);
    active_load_stack.erase(resolved);
    return ok;
}

bool SceneManager::parse_scene_buffer(
    std::vector<char>& buffer,
    Framework::EntityHandle parent_handle,
    u64 scope_seed,
    std::unordered_set<std::string>& active_load_stack)
{
    IO::IPlatformIORef const& io = IO::get();
    ryml::Tree tree = ryml::parse_in_place(ryml::substr(buffer.data(), buffer.size()));
    ryml::ConstNodeRef root = tree.crootref();
    if (!root.is_map())
    {
        LOG_ERROR(IO, "SceneManager: Invalid YAML root");
        return false;
    }

    // -------------------------------------------------------------------------
    // Format v1 (version: 1, entities: [...], supports nested scenes + overrides)
    // -------------------------------------------------------------------------
    if (root.has_child("version") && root.has_child("entities"))
    {
        if (scope_seed == 0 && root.has_child("name"))
        {
            m_scene_name = to_std_string(root["name"].val());
        }

        std::unordered_map<u64, Framework::EntityHandle> local_id_to_handle;
        ryml::ConstNodeRef entities = root["entities"];

        if (entities.is_seq())
        {
            for (ryml::ConstNodeRef ent_node : entities.children())
            {
                if (!ent_node.is_map())
                {
                    continue;
                }

                u64 local_id = 0;
                if (ent_node.has_child("id"))
                {
                    parse_u64_hex_or_dec(ent_node["id"].val(), local_id);
                }
                u64 const runtime_id = local_id != 0
                    ? combine_scoped_id(scope_seed, local_id)
                    : Identifier64::create_guid().get_hash();

                Framework::EntityHandle handle = m_world->create_entity(Identifier64(runtime_id));
                if (ent_node.has_child("name"))
                {
                    handle->set_name(to_std_string(ent_node["name"].val()));
                }

                // Parent resolution
                Framework::EntityHandle target_parent = parent_handle;
                if (ent_node.has_child("parent"))
                {
                    u64 parent_local_id = 0;
                    if (parse_u64_hex_or_dec(ent_node["parent"].val(), parent_local_id))
                    {
                        if (auto it = local_id_to_handle.find(parent_local_id); it != local_id_to_handle.end())
                        {
                            target_parent = it->second;
                        }
                    }
                }
                m_world->attach_to(target_parent, handle);

                if (local_id != 0)
                {
                    local_id_to_handle[local_id] = handle;
                }

                // Transform
                if (ent_node.has_child("position"))
                {
                    f32 v[3]{};
                    if (parse_float_seq(ent_node["position"], v, 3))
                    {
                        handle->set_local_position(hlslpp::float3(v[0], v[1], v[2]));
                    }
                }
                if (ent_node.has_child("rotation"))
                {
                    f32 v[4]{};
                    if (parse_float_seq(ent_node["rotation"], v, 4))
                    {
                        handle->set_rotation(hlslpp::quaternion(v[0], v[1], v[2], v[3]));
                    }
                }
                if (ent_node.has_child("scale"))
                {
                    f32 v[3]{};
                    if (parse_float_seq(ent_node["scale"], v, 3))
                    {
                        handle->set_local_scale(hlslpp::float3(v[0], v[1], v[2]));
                    }
                }

                // Components via TypeManager
                if (ent_node.has_child("components") && ent_node["components"].is_seq())
                {
                    TypeManager* type_mgr = TypeManager::instance();
                    for (ryml::ConstNodeRef comp_node : ent_node["components"].children())
                    {
                        if (!comp_node.is_map() || !comp_node.has_child("type"))
                        {
                            continue;
                        }
                        std::string const type_path = to_std_string(comp_node["type"].val());
                        Framework::Component* comp = type_mgr->create_object<Framework::Component>(type_path);
                        if (!comp)
                        {
                            LOG_WARNING(IO, "SceneManager: Unknown component type '{}'", type_path);
                            continue;
                        }

                        read_component_fields_from_yaml(comp_node, comp);
                        m_world->attach_to(handle, comp);
                    }
                }

                // Nested scene instancing
                if (ent_node.has_child("scene"))
                {
                    std::string const nested_path = to_std_string(ent_node["scene"].val());
                    load_scene_into_parent(nested_path, handle, runtime_id, active_load_stack);

                    // Apply property overrides to instanced child entities
                    if (ent_node.has_child("overrides") && ent_node["overrides"].is_seq())
                    {
                        for (ryml::ConstNodeRef ov_node : ent_node["overrides"].children())
                        {
                            if (!ov_node.is_map() || !ov_node.has_child("target"))
                            {
                                continue;
                            }
                            u64 target_local_id = 0;
                            if (!parse_u64_hex_or_dec(ov_node["target"].val(), target_local_id))
                            {
                                continue;
                            }

                            u64 const target_runtime_id = combine_scoped_id(runtime_id, target_local_id);
                            Framework::EntityHandle target_ent = m_world->find_by_id(Identifier64(target_runtime_id));
                            if (!target_ent.is_valid())
                            {
                                continue;
                            }

                            if (ov_node.has_child("position"))
                            {
                                f32 v[3]{};
                                if (parse_float_seq(ov_node["position"], v, 3))
                                {
                                    target_ent->set_local_position(hlslpp::float3(v[0], v[1], v[2]));
                                }
                            }
                            if (ov_node.has_child("rotation"))
                            {
                                f32 v[4]{};
                                if (parse_float_seq(ov_node["rotation"], v, 4))
                                {
                                    target_ent->set_rotation(hlslpp::quaternion(v[0], v[1], v[2], v[3]));
                                }
                            }
                            if (ov_node.has_child("scale"))
                            {
                                f32 v[3]{};
                                if (parse_float_seq(ov_node["scale"], v, 3))
                                {
                                    target_ent->set_local_scale(hlslpp::float3(v[0], v[1], v[2]));
                                }
                            }
                            if (ov_node.has_child("components") && ov_node["components"].is_seq())
                            {
                                for (ryml::ConstNodeRef ov_comp : ov_node["components"].children())
                                {
                                    if (!ov_comp.is_map() || !ov_comp.has_child("type"))
                                    {
                                        continue;
                                    }
                                    std::string const type_path = to_std_string(ov_comp["type"].val());
                                    for (Framework::Component* existing : target_ent->get_components())
                                    {
                                        if (existing && existing->get_type() && type_path == existing->get_type()->m_path)
                                        {
                                            read_component_fields_from_yaml(ov_comp, existing);
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        return true;
    }

    // -------------------------------------------------------------------------
    // Legacy format fallback (top-level Models: [...])
    // -------------------------------------------------------------------------
    if (root.has_child("Models") && root["Models"].is_seq())
    {
        for (ryml::ConstNodeRef model_node : root["Models"].children())
        {
            if (!model_node.is_map() || !model_node.has_child("mesh"))
            {
                continue;
            }

            std::string const mesh = to_std_string(model_node["mesh"].val());
            if (!io || !io->exists(mesh.c_str()))
            {
                continue;
            }

            Framework::EntityHandle handle = m_world->create_entity();
            if (model_node.has_child("name"))
            {
                handle->set_name(to_std_string(model_node["name"].val()));
            }
            m_world->attach_to(parent_handle, handle);

            if (model_node.has_child("position"))
            {
                f32 pos[3]{};
                if (parse_csv_floats(model_node["position"].val(), pos, 3))
                {
                    handle->set_local_position(hlslpp::float3(pos[0], pos[1], pos[2]));
                }
            }
            if (model_node.has_child("scale"))
            {
                f32 sc[3]{ 1.0f, 1.0f, 1.0f };
                if (parse_csv_floats(model_node["scale"].val(), sc, 3))
                {
                    handle->set_local_scale(hlslpp::float3(sc[0], sc[1], sc[2]));
                }
            }
            if (model_node.has_child("rotation"))
            {
                f32 rot[3]{};
                if (parse_csv_floats(model_node["rotation"].val(), rot, 3))
                {
                    handle->set_rotation(hlslpp::quaternion::rotation_euler_zxy(hlslpp::float3(rot[0], rot[1], rot[2])));
                }
            }

            auto* model_comp = handle->create_component<Framework::ModelComponent>();
            model_comp->set_model_path(mesh);
        }

        // Legacy scenes had an implicit directional sun light
        if (scope_seed == 0)
        {
            Framework::EntityHandle sun = m_world->create_entity();
            sun->set_name("Sun");
            sun->set_local_position(hlslpp::float3(10.0f, 10.0f, 0.0f));
            hlslpp::quaternion const sun_pitch = hlslpp::quaternion::rotation_axis(hlslpp::float3(1.0f, 0.0f, 0.0f), hlslpp::radians(hlslpp::float1(45.0f)));
            hlslpp::quaternion const sun_yaw = hlslpp::quaternion::rotation_axis(hlslpp::float3(0.0f, 1.0f, 0.0f), hlslpp::radians(hlslpp::float1(-90.0f)));
            sun->set_rotation(hlslpp::mul(sun_yaw, sun_pitch));
            m_world->attach_to(parent_handle, sun);

            auto* light_comp = sun->create_component<Framework::LightComponent>();
            light_comp->set_light_type(static_cast<u32>(RenderWorldLight::LightType::Directional));
            light_comp->set_color(hlslpp::float3(1.0f, 1.0f, 1.0f));
            light_comp->set_intensity(1.0f);
            light_comp->set_casts_shadow(true);
        }

        return true;
    }

    LOG_WARNING(IO, "SceneManager: Unrecognized scene format");
    return false;
}

std::string SceneManager::serialize_to_string() const
{
    if (!m_world)
    {
        return {};
    }

    ryml::Tree tree;
    ryml::NodeRef root = tree.rootref();
    root |= ryml::MAP;
    root["version"] << 1;
    root["name"] << ryml::csubstr(m_scene_name.data(), m_scene_name.size());
    root["name"] |= ryml::VAL_DQUO;

    ryml::NodeRef entities_seq = root["entities"];
    entities_seq |= ryml::SEQ;

    Framework::EntityHandle world_root = m_world->get_root();
    if (world_root.is_valid())
    {
        for (Framework::EntityHandle child : world_root->get_children())
        {
            write_entity_recursive(tree, entities_seq, child, 0);
        }
    }

    return ryml::emitrs_yaml<std::string>(tree);
}

bool SceneManager::deserialize_from_string(std::string const& yaml_data)
{
    if (!m_world || !m_render_world || yaml_data.empty())
    {
        return false;
    }

    m_world->clear();
    m_render_world->clear();

    std::vector<char> buffer(yaml_data.begin(), yaml_data.end());
    std::unordered_set<std::string> active_load_stack;
    return parse_scene_buffer(buffer, m_world->get_root(), 0, active_load_stack);
}

bool SceneManager::save_scene(std::string const& path)
{
    IO::IPlatformIORef const& io = IO::get();
    if (!io)
    {
        return false;
    }

    std::string const yaml_out = serialize_to_string();
    if (yaml_out.empty())
    {
        return false;
    }

    std::string const resolved = io->resolve_path(path);
    IO::IFileRef file = io->open_file(resolved.c_str(), IO::Mode::Write, true);
    if (!file)
    {
        LOG_ERROR(IO, "SceneManager::save_scene: failed to open '{}' for writing", resolved);
        return false;
    }

    file->write(yaml_out.data(), static_cast<u32>(yaml_out.size()));
    m_current_scene_path = path;
    auto const u8_stem = std::filesystem::path(path).stem().u8string();
    m_scene_name = std::string(u8_stem.begin(), u8_stem.end());
    m_dirty = false;
    LOG_INFO(System, "SceneManager: Saved scene to '{}'", path);
    return true;
}

RenderWorldLightRef SceneManager::get_primary_directional_light() const
{
    if (!m_render_world)
    {
        return nullptr;
    }

    for (RenderWorldLightRef const& light : m_render_world->get_lights())
    {
        if (light && light->is_directional())
        {
            return light;
        }
    }
    return nullptr;
}
