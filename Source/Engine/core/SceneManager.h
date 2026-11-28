#pragma once

#include "framework/World.h"
#include "graphics/RenderWorld.h"

#include <memory>
#include <string>
#include <unordered_set>

namespace Framework
{
class LightComponent;
}

class ENGINE_API SceneManager final
{
public:
    SceneManager(std::shared_ptr<Framework::World> world, std::shared_ptr<RenderWorld> render_world);
    ~SceneManager() = default;

    SceneManager(SceneManager const&) = delete;
    SceneManager& operator=(SceneManager const&) = delete;

    // Clears World and RenderWorld into a fresh empty scene.
    void new_scene(std::string const& name = "Untitled Scene");

    // Loads a v1 rapidyaml scene (including nested scenes + overrides) or legacy Models: YAML scene.
    bool load_scene(std::string const& path);

    // Reloads the currently active scene path.
    bool reload_scene();

    // Saves the current World entities and reflected components to v1 YAML via rapidyaml.
    bool save_scene(std::string const& path);

    // Instantiates another .scene file as a child subtree under parent_handle (or root if invalid).
    Framework::EntityHandle insert_nested_scene(std::string const& path, Framework::EntityHandle parent_handle = {});

    // In-memory YAML snapshot helpers (used by Editor Play/Stop state restoration).
    std::string serialize_to_string() const;
    bool deserialize_from_string(std::string const& yaml_data);

    std::string const& get_current_scene_path() const { return m_current_scene_path; }
    std::string const& get_scene_name() const { return m_scene_name; }

    bool is_dirty() const { return m_dirty; }
    void mark_dirty() { m_dirty = true; }
    void clear_dirty() { m_dirty = false; }

    // Convenience helper to find the first directional light in the active scene.
    RenderWorldLightRef get_primary_directional_light() const;

private:
    bool load_scene_into_parent(
        std::string const& path,
        Framework::EntityHandle parent_handle,
        u64 scope_seed,
        std::unordered_set<std::string>& active_load_stack);

    bool parse_scene_buffer(
        std::vector<char>& buffer,
        Framework::EntityHandle parent_handle,
        u64 scope_seed,
        std::unordered_set<std::string>& active_load_stack);

    std::shared_ptr<Framework::World> m_world;
    std::shared_ptr<RenderWorld> m_render_world;

    std::string m_current_scene_path;
    std::string m_scene_name = "Untitled Scene";
    bool m_dirty = false;
};
