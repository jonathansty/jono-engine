#include "tests.pch.h"

#include "core/GlobalContext.h"

#include <cmath>

namespace
{

template <typename T>
T* find_component(Framework::Entity* ent)
{
    if (!ent)
    {
        return nullptr;
    }
    TypeMetaData const* target_type = T::get_static_type();
    for (Framework::Component* comp : ent->get_components())
    {
        if (comp && comp->get_type() == target_type)
        {
            return static_cast<T*>(comp);
        }
    }
    return nullptr;
}

std::filesystem::path get_temp_test_root()
{
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "jono_engine_scene_tests";
    std::filesystem::create_directories(dir);
    return dir;
}

void ensure_test_runtime_initialized()
{
    // Force linker to retain reflected CoreComponents registration
    Assert::IsNotNull(Framework::ModelComponent::get_static_type());
    Assert::IsNotNull(Framework::LightComponent::get_static_type());
    Assert::IsNotNull(Framework::CameraComponent::get_static_type());

    if (!IO::get())
    {
        auto io = IO::create();
        auto const u8_root = get_temp_test_root().u8string();
        std::string const root_str(u8_root.begin(), u8_root.end());
        io->mount(root_str.c_str());
        IO::set(io);
        get_global_context()->m_platform_io = io.get();
    }

    if (!::Logger::is_created())
    {
        ::Logger::create();
        ::Logger::instance()->init();
    }
}

void assert_ascii_clean(std::string const& yaml)
{
    Assert::IsFalse(yaml.empty(), L"Serialized YAML should not be empty.");
    for (unsigned char ch : yaml)
    {
        bool const valid_char = (ch == '\n' || ch == '\r' || ch == '\t' || (ch >= 0x20 && ch <= 0x7E));
        Assert::IsTrue(valid_char, L"Serialized YAML contains non-ASCII / corrupted characters.");
    }
    Assert::IsTrue(yaml.find('?') == std::string::npos, L"Serialized YAML contains unexpected '?' characters.");
}

Framework::Entity* find_child_by_name(Framework::EntityHandle parent, std::string const& name)
{
    if (!parent.is_valid())
    {
        return nullptr;
    }
    for (Framework::EntityHandle child : parent->get_children())
    {
        if (child.is_valid() && child->get_name() && name == child->get_name())
        {
            return child.get();
        }
    }
    return nullptr;
}

} // namespace

TEST_CLASS(SceneManagerTests)
{
public:
    TEST_CLASS_INITIALIZE(class_init)
    {
        ensure_test_runtime_initialized();
    }

    TEST_METHOD(save_and_reload_two_entities_same_model)
    {
        auto world = Framework::World::create();
        auto render_world = std::make_shared<RenderWorld>();
        render_world->init();
        SceneManager sm(world, render_world);

        sm.new_scene("TwoModels");

        constexpr char const* c_mesh_path = "res:/Blockout/Cube.glb";

        Framework::EntityHandle ent_a = world->create_entity();
        ent_a->set_name("CubeA");
        ent_a->set_local_position(float3(1.0f, 2.0f, 3.0f));
        ent_a->set_local_scale(float3(1.0f, 1.0f, 1.0f));
        world->attach_to_root(ent_a);
        auto* comp_a = ent_a->create_component<Framework::ModelComponent>();
        comp_a->set_model_path(c_mesh_path);

        Framework::EntityHandle ent_b = world->create_entity();
        ent_b->set_name("CubeB");
        ent_b->set_local_position(float3(-4.0f, 5.0f, 6.0f));
        ent_b->set_local_scale(float3(2.0f, 2.0f, 2.0f));
        world->attach_to_root(ent_b);
        auto* comp_b = ent_b->create_component<Framework::ModelComponent>();
        comp_b->set_model_path(c_mesh_path);

        std::string const yaml = sm.serialize_to_string();
        assert_ascii_clean(yaml);

        constexpr char const* c_scene_path = "res:/two_entities_same_model.scene";
        Assert::IsTrue(sm.save_scene(c_scene_path), L"save_scene failed.");
        Assert::IsFalse(sm.is_dirty(), L"Scene should not be dirty immediately after save.");

        // Reload into the same SceneManager (clears World & RenderWorld and parses from disk)
        Assert::IsTrue(sm.load_scene(c_scene_path), L"load_scene failed.");
        Assert::IsFalse(sm.is_dirty(), L"Scene should not be dirty immediately after load.");

        Framework::EntityHandle root = world->get_root();
        Assert::AreEqual<size_t>(2, root->get_children().size(), L"Expected 2 root entities after reload.");

        Framework::Entity* loaded_a = find_child_by_name(root, "CubeA");
        Framework::Entity* loaded_b = find_child_by_name(root, "CubeB");
        Assert::IsNotNull(loaded_a, L"CubeA missing after reload.");
        Assert::IsNotNull(loaded_b, L"CubeB missing after reload.");

        auto* loaded_comp_a = find_component<Framework::ModelComponent>(loaded_a);
        auto* loaded_comp_b = find_component<Framework::ModelComponent>(loaded_b);
        Assert::IsNotNull(loaded_comp_a, L"CubeA is missing ModelComponent after reload.");
        Assert::IsNotNull(loaded_comp_b, L"CubeB is missing ModelComponent after reload.");

        Assert::AreEqual(std::string(c_mesh_path), loaded_comp_a->get_model_path(), L"CubeA mesh path mismatch.");
        Assert::AreEqual(std::string(c_mesh_path), loaded_comp_b->get_model_path(), L"CubeB mesh path mismatch.");

        f32 pos_b[4]{};
        hlslpp::store(loaded_b->get_local_position(), pos_b);
        Assert::IsTrue(std::fabs(pos_b[0] - (-4.0f)) < 1e-3f);
        Assert::IsTrue(std::fabs(pos_b[1] - 5.0f) < 1e-3f);
        Assert::IsTrue(std::fabs(pos_b[2] - 6.0f) < 1e-3f);
    }

    TEST_METHOD(save_and_reload_many_entities_arena_growth)
    {
        auto world = Framework::World::create();
        auto render_world = std::make_shared<RenderWorld>();
        render_world->init();
        SceneManager sm(world, render_world);

        sm.new_scene("ArenaStress");

        constexpr size_t c_entity_count = 25;
        constexpr char const* c_mesh_path = "res:/Blockout/Cube.glb";

        for (size_t i = 0; i < c_entity_count; ++i)
        {
            Framework::EntityHandle ent = world->create_entity();
            ent->set_name(fmt::format("Cube_{}", i));
            ent->set_local_position(float3(static_cast<f32>(i) * 2.0f, 0.5f, 0.0f));
            world->attach_to_root(ent);

            auto* comp = ent->create_component<Framework::ModelComponent>();
            comp->set_model_path(c_mesh_path);
        }

        std::string const yaml = sm.serialize_to_string();
        assert_ascii_clean(yaml);

        constexpr char const* c_scene_path = "res:/many_entities.scene";
        Assert::IsTrue(sm.save_scene(c_scene_path));
        Assert::IsTrue(sm.load_scene(c_scene_path));

        Framework::EntityHandle root = world->get_root();
        Assert::AreEqual<size_t>(c_entity_count, root->get_children().size(), L"Entity count mismatch after reload.");

        for (size_t i = 0; i < c_entity_count; ++i)
        {
            Framework::Entity* ent = find_child_by_name(root, fmt::format("Cube_{}", i));
            Assert::IsNotNull(ent, L"Entity missing after reload.");

            auto* comp = find_component<Framework::ModelComponent>(ent);
            Assert::IsNotNull(comp, L"ModelComponent missing after reload.");
            Assert::AreEqual(std::string(c_mesh_path), comp->get_model_path(), L"Model path corrupted after reload.");
        }
    }

    TEST_METHOD(serialize_deserialize_string_preserves_hierarchy_and_components)
    {
        auto world = Framework::World::create();
        auto render_world = std::make_shared<RenderWorld>();
        render_world->init();
        SceneManager sm(world, render_world);

        sm.new_scene("HierarchyTest");

        Framework::EntityHandle parent = world->create_entity();
        parent->set_name("ParentGroup");
        parent->set_local_position(float3(10.0f, 0.0f, 0.0f));
        world->attach_to_root(parent);

        Framework::EntityHandle child = world->create_entity();
        child->set_name("ChildModel");
        child->set_local_position(float3(0.0f, 3.0f, 0.0f));
        world->attach_to(parent, child);
        auto* model_comp = child->create_component<Framework::ModelComponent>();
        model_comp->set_model_path("res:/Models/sphere.glb");

        Framework::EntityHandle sun = world->create_entity();
        sun->set_name("SunLight");
        world->attach_to_root(sun);
        auto* light_comp = sun->create_component<Framework::LightComponent>();
        light_comp->set_intensity(2.5f);
        light_comp->set_casts_shadow(true);

        std::string const snapshot = sm.serialize_to_string();
        assert_ascii_clean(snapshot);

        Assert::IsTrue(sm.deserialize_from_string(snapshot));

        Framework::EntityHandle root = world->get_root();
        Assert::AreEqual<size_t>(2, root->get_children().size());

        Framework::Entity* loaded_parent = find_child_by_name(root, "ParentGroup");
        Assert::IsNotNull(loaded_parent);
        Assert::AreEqual<size_t>(1, loaded_parent->get_children().size());

        Framework::Entity* loaded_child = loaded_parent->get_children()[0].get();
        Assert::IsNotNull(loaded_child);
        Assert::AreEqual(std::string("ChildModel"), std::string(loaded_child->get_name()));
        auto* loaded_model = find_component<Framework::ModelComponent>(loaded_child);
        Assert::IsNotNull(loaded_model);
        Assert::AreEqual(std::string("res:/Models/sphere.glb"), loaded_model->get_model_path());

        Framework::Entity* loaded_sun = find_child_by_name(root, "SunLight");
        Assert::IsNotNull(loaded_sun);
        auto* loaded_light = find_component<Framework::LightComponent>(loaded_sun);
        Assert::IsNotNull(loaded_light);
        Assert::IsTrue(std::fabs(loaded_light->get_intensity() - 2.5f) < 1e-3f);
        Assert::IsTrue(loaded_light->get_casts_shadow());
    }

    TEST_METHOD(nested_scene_insert_and_cycle_guard)
    {
        auto world = Framework::World::create();
        auto render_world = std::make_shared<RenderWorld>();
        render_world->init();
        SceneManager sm(world, render_world);

        // Create and save a small prefab/child scene
        sm.new_scene("PropScene");
        Framework::EntityHandle prop = world->create_entity();
        prop->set_name("PropCube");
        world->attach_to_root(prop);
        prop->create_component<Framework::ModelComponent>()->set_model_path("res:/Blockout/Cube.glb");

        constexpr char const* c_child_scene = "res:/nested_prop.scene";
        Assert::IsTrue(sm.save_scene(c_child_scene));

        // Create a parent scene and insert the child scene twice
        sm.new_scene("MainScene");
        constexpr char const* c_parent_scene = "res:/nested_main.scene";
        Assert::IsTrue(sm.save_scene(c_parent_scene));

        Framework::EntityHandle inst1 = sm.insert_nested_scene(c_child_scene);
        Framework::EntityHandle inst2 = sm.insert_nested_scene(c_child_scene);
        Assert::IsTrue(inst1.is_valid(), L"First nested scene insert failed.");
        Assert::IsTrue(inst2.is_valid(), L"Second nested scene insert failed.");
        Assert::IsTrue(sm.is_dirty(), L"Inserting a nested scene should mark scene dirty.");

        // Each instance should have its own child entity with a working ModelComponent
        Assert::AreEqual<size_t>(1, inst1->get_children().size());
        Assert::AreEqual<size_t>(1, inst2->get_children().size());
        Assert::IsNotNull(find_component<Framework::ModelComponent>(inst1->get_children()[0].get()));
        Assert::IsNotNull(find_component<Framework::ModelComponent>(inst2->get_children()[0].get()));

        // Self-inclusion must be rejected by cycle guard
        Framework::EntityHandle cyclic = sm.insert_nested_scene(c_parent_scene);
        Assert::IsFalse(cyclic.is_valid(), L"Self-inclusion nested scene should be rejected.");
    }
};
