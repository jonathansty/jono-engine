#pragma once

#include "singleton.h"
#include "Box2DDebugRenderer.h"
#include "CommandLine.h"
#include "GlobalContext.h"
#include "GameSettings.h"
#include "EngineCfg.h"
#include <functional>
#include <memory>
#include "graphics/Perf.h"
#include "graphics/GraphicsThread.h"
#include <box2d/b2_world_callbacks.h>
#include <box2d/b2_settings.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <semaphore>
#include "core/SmartPtr.h"

struct ContactData
{
    b2BodyUserData contact_listener_ptr{};
    b2FixtureUserData act_this_ptr{};
    b2FixtureUserData act_other_ptr{};
};

struct ImpulseData
{
    b2BodyUserData contact_listener_a_ptr{};
    b2BodyUserData contact_listener_b_ptr{};
    f64 impulse_a = 0.0;
    f64 impulse_b = 0.0;
    void* act_a_ptr = nullptr;
    void* act_b_ptr = nullptr;
};

class Bitmap;
class Font;
class InputManager;
class AbstractGame;
class XAudioSystem;
class PrecisionTimer;
class EngineWindow;
class RenderWorld;
class MetricsOverlay;
class OverlayManager;
struct IEditorHost;
class b2World;
class b2ContactFilter;
class ContactListener;
class SceneManager;
struct SDL_Window;
union SDL_Event;
struct IDWriteFactory;

namespace enki
{
class TaskScheduler;
}

namespace IO
{
class IPlatformIO;
}

namespace Graphics
{
class GraphicsDevice;
class D2DRenderContext;
class Renderer;
}

namespace Perf
{
class Timer;
}

#if FEATURE_D2D
using Graphics::BitmapInterpolationMode;
#endif

namespace Framework
{
class Entity;
class World;
}

class ENGINE_API GameEngine final : public TSingleton<GameEngine>, public b2ContactListener
{
    friend class TSingleton<GameEngine>;
    friend class Graphics::Renderer;
    friend class GraphicsThread;

public:
    static constexpr f64 c_fixed_physics_timestep = 1.0 / 60.0;

    GameEngine();
    ~GameEngine() override;

    GameEngine(GameEngine const&) = delete;
    GameEngine& operator=(GameEngine const&) = delete;

    // Entry point to run a specific game
    static int run(HINSTANCE h_instance, Cli::CommandLine const& cmd_line, int cmd_show, std::unique_ptr<class AbstractGame>&& game);

public:
    bool startup();
    void update(f64 dt);
    void shutdown();

    // Quits the game
    void quit();

    // Box2D virtual overloads
    void BeginContact(b2Contact* contact_ptr) override;
    void EndContact(b2Contact* contact_ptr) override;
    void PreSolve(b2Contact* contact, b2Manifold const* old_manifold) override;
    void PostSolve(b2Contact* contact, b2ContactImpulse const* impulse) override;

    //! Darkens the output and displays the physics debug rendering
    void set_physics_debug_rendering(bool enable);

    // Accessor Methods
    std::string get_window_title() const;
    ImVec2 get_viewport_size(int id = 0) const;
    ImVec2 get_viewport_pos(int id = 0) const;
    ImVec2 get_window_size() const;
    int get_window_width() const;
    int get_window_height() const;

    bool want_capture_mouse() const;
    bool want_capture_keyboard() const;

    // Mouse position relative to the viewport position (Should be used in most cases for game logic)
    float2 get_mouse_pos_in_viewport() const;

    // Mouse position relative to the window
    float2 get_mouse_pos_in_window() const;

    std::unique_ptr<struct IAudioSystem> const& get_audio_system() const { return m_audio_system; }
    std::shared_ptr<b2World> const& get_box2d_world() const { return m_box2d_world; }

    void apply_game_cfg(GameCfg& game_settings);

    void set_vsync_enabled(bool vsync);
    bool get_vsync_enabled() const;

    // The overlay manager manages all active IMGUI debug overlays
    std::shared_ptr<OverlayManager> const& get_overlay_manager() const;
    MetricsOverlay const* get_metrics_overlay() const { return m_metrics_overlay; }

    // Enables/disables physics simulation stepping.
    void set_physics_step(bool enabled);

    bool is_viewport_focused() const;
    bool is_input_captured() const;

    // Returns the platform IO interface
    std::shared_ptr<IO::IPlatformIO> get_io() const { return m_platform_io; }

    // Returns the current render world
    std::shared_ptr<RenderWorld> get_render_world() const { return m_render_world; }

    // Returns the current game world
    std::shared_ptr<Framework::World> get_world() const { return m_world; }

    // Returns the scene manager
    SceneManager* get_scene_manager() const { return m_scene_manager.get(); }

    // Reloads all compiled shaders and rebinds material resources
    void reload_all_shaders();

    enum class BuildMenuOrder
    {
        First,
        Last
    };
    void set_build_menu_callback(std::function<void(BuildMenuOrder)> fn) { m_build_menu = std::move(fn); }
    void invoke_game_menu_callback(BuildMenuOrder order) const;

    IDWriteFactory* get_dwrite_factory() const;

    SDL_Window* get_window() const;

    ImGuiID get_property_dock_id() const { return m_property_dock_id; }
    void set_property_dock_id(ImGuiID id) { m_property_dock_id = id; }

    void set_editor_host(std::unique_ptr<IEditorHost> editor_host);
    IEditorHost* get_editor_host() const { return m_editor_host.get(); }

    void update_viewport_layout(u32 x, u32 y, u32 width, u32 height, float2 screen_pos, bool focused);
    ImTextureID get_viewport_texture_id(ImVec2& out_max_uv) const;

    // Mouse picking in the game viewport. x/y are viewport pixels (origin top-left).
    // The result arrives a few frames later; match it to the request with request_id.
    // out_object_id is RenderWorldInstance::m_object_id, or 0 when nothing was hit.
    void request_viewport_pick(u32 x, u32 y, u32 request_id);
    bool consume_viewport_pick(u32& out_request_id, u32& out_object_id);

    // Selection outline in the game viewport. object_id is RenderWorldInstance::m_object_id, 0 hides the outline.
    void set_viewport_selected_object_id(u32 object_id);

    ImTextureID get_imgui_texture_id(GraphicsResourceHandle srv) const;

private:
    // Sets the current game implementation
    void set_game(std::unique_ptr<AbstractGame>&& game_ptr);

    // Sets the current command line
    void set_command_line(Cli::CommandLine const& cmd_line) { m_command_line = cmd_line; }

    // Opens the application window.
    bool init_sub_systems();
    bool init_window();

    void deinit_sub_systems();

    void process_event(SDL_Event& e);

    void set_window_title(std::string const& title_ref);

    // Direct2D methods
    void render_d2d();

    // Trigger Contacts are stored as pairs in a std::vector.
    // Iterates the vector and calls the ContactListeners
    // This for begin and endcontacts
    void call_listeners();

    void sync();

    // Callback for applications to create custom menu
    std::function<void(BuildMenuOrder)> m_build_menu;

private:
    static constexpr char const* c_root_imgui_id = "RootWindow##Root";

    static enki::TaskScheduler* s_task_scheduler;
    static std::thread::id s_main_thread_id;

    enum class GpuTimer
    {
        Frame,
        Count
    };

    std::unique_ptr<EngineWindow> m_window;

    std::array<Perf::Timer, 50> m_gpu_timings;
    Cli::CommandLine m_command_line;

    // Window properties
    std::string m_window_title;
    s32 m_window_width = 0;
    s32 m_window_height = 0;

    // Viewport properties
    u32 m_viewport_x = 0;
    u32 m_viewport_y = 0;
    u32 m_viewport_width = 0;
    u32 m_viewport_height = 0;
    float2 m_viewport_pos{};

    // Object id of the editor selection (outline). Main thread; copied into each RenderFrame.
    u32 m_selected_object_id = 0;

    // Renderer::get_target_generation() at the start of this frame's UI. Main thread; copied into each RenderFrame.
    u32 m_ui_target_generation = 0;

    // Imgui Window IDs
    ImGuiID m_viewport_imgui_id{};
    ImGuiID m_dock_imgui_id{};
    ImGuiID m_property_dock_id{};

    // Fonts used for text rendering
    std::shared_ptr<Font> m_default_font;

    // Box2D
    std::shared_ptr<b2World> m_box2d_world;
    std::shared_ptr<b2ContactFilter> m_box2d_contact_filter;
    f64 m_box2d_time = 0.0;

#if FEATURE_D2D
    Box2DDebugRenderer m_box2d_debug_renderer;
#endif

    std::vector<ContactData> m_box2d_begin_contact_data;
    std::vector<ContactData> m_box2d_end_contact_data;
    std::vector<ImpulseData> m_box2d_impulse_data;
    float2 m_gravity{};

    // Systems
    std::unique_ptr<PrecisionTimer> m_frame_timer;
    std::unique_ptr<InputManager> m_input_manager;

    std::unique_ptr<struct IAudioSystem> m_audio_system;

    MetricsOverlay* m_metrics_overlay = nullptr;
    std::shared_ptr<OverlayManager> m_overlay_manager;
    GameCfg m_game_cfg{};
    EngineCfg m_engine_cfg{};

    std::shared_ptr<IO::IPlatformIO> m_platform_io;

    // Game world and render world should be in sync!
    std::shared_ptr<RenderWorld> m_render_world;

    std::shared_ptr<Framework::World> m_world;
    std::unique_ptr<AbstractGame> m_game;

#if FEATURE_2D
    SharedPtr<class Graphics::D2DRenderContext> m_d2d_render_context;
#endif

    std::unique_ptr<Graphics::GraphicsDevice> m_graphics_device;
    GraphicsThread m_graphics_thread;
    std::binary_semaphore m_signal_main_to_graphics;
    std::binary_semaphore m_signal_graphics_to_main;

    f64 m_time_accum = 0.0;
    f64 m_time_t = 0.0;

    bool m_is_running : 1 = false;
    bool m_should_sleep : 1 = false;
    bool m_can_paint_2d : 1 = false;
    bool m_viewport_is_focused : 1 = false;
    bool m_vsync_enabled : 1 = false;
    bool m_debug_physics_rendering : 1 = false;
    bool m_recreate_game_texture_requested : 1 = false;
    bool m_recreate_swapchain_requested : 1 = false;
    bool m_physics_step_enabled : 1 = false;

    // State for debug tools
    bool m_show_viewport = true;
    bool m_show_imgui_demo = false;
    bool m_show_implot_demo = false;
    bool m_show_entity_editor = false;

    SharedPtr<Graphics::Renderer> m_renderer;

    std::unique_ptr<IEditorHost> m_editor_host;
    std::unique_ptr<SceneManager> m_scene_manager;

    friend class MetricsOverlay;
    friend class EngineLoop;
};
