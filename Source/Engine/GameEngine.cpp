#include "engine.pch.h"
#include "GameEngine.h"

#include "AbstractGame.h"
#include "ContactListener.h"

#include "Debug/ImGuiOverlays.h"
#include "Debug/MetricsOverlay.h"
#include "Debug/RTTIDebugOverlay.h"

#include "core/Logging.h"
#include "core/Memory.h"

#include "Engine/core/ResourceLoader.h"
#include "Engine/core/Material.h"
#include "Engine/core/MaterialResource.h"
#include "Engine/core/TextureResource.h"
#include "AudioSystem.h"
#include "Font.h"
#include "graphics/Graphics.h"
#include "InputManager.h"
#include "PrecisionTimer.h"

#include "graphics/ShaderCompiler.h"

#include "graphics/Perf.h"
#include "graphics/ShaderCache.h"

#include "EngineLoop.h"

#include "Editor/Widgets.h"

// DirectXTK header
#include <Effects.h>

int g_debug_mode = 0;

static constexpr u32 c_max_task_threads = 8;

// Static task scheduler used for loading assets and executing multi threaded work loads
enki::TaskScheduler* GameEngine::s_task_scheduler = nullptr;

// Thread ID used to identify if we are on the main thread.
std::thread::id GameEngine::s_main_thread_id;

// #TODO: Remove this once full 2D graphics has been refactored into it's own context
#if FEATURE_D2D
using Graphics::BitmapInterpolationMode;
#endif

static constexpr Shaders::float2 c_gravity = Shaders::float2(0.0f, -9.81f);

GameEngine::GameEngine()
  : m_window(nullptr)
  , m_gpu_timings()
  , m_command_line()
  , m_window_title()
  , m_window_width(0)
  , m_window_height(0)
  , m_viewport_width(0)
  , m_viewport_height(0)
  , m_viewport_pos()
  , m_viewport_imgui_id()
  , m_dock_imgui_id()
  , m_default_font(nullptr)
  , m_box2d_world(nullptr)
  , m_box2d_contact_filter(nullptr)
  , m_box2d_time(0.0)
#if FEATURE_D2D
  , m_box2d_debug_renderer()
#endif
  , m_box2d_begin_contact_data()
  , m_box2d_end_contact_data()
  , m_box2d_impulse_data()
  , m_gravity(c_gravity)
  , m_frame_timer(nullptr)
  , m_input_manager(nullptr)
  , m_audio_system(nullptr)
  , m_metrics_overlay(nullptr)
  , m_overlay_manager(nullptr)
  , m_game_cfg()
  , m_engine_cfg()
  , m_platform_io(nullptr)
  , m_render_world(nullptr)
  , m_world(nullptr)
  , m_game(nullptr)
  , m_graphics_device(nullptr)
  , m_signal_main_to_graphics(0)
  , m_signal_graphics_to_main(0)
  , m_time_accum(0.0)
  , m_time_t(0.0)
  , m_is_running(false)
  , m_can_paint_2d(false)
  , m_viewport_is_focused(false)
  , m_vsync_enabled(false)
  , m_debug_physics_rendering(false)
  , m_recreate_game_texture_requested(false)
  , m_recreate_swapchain_requested(false)
  , m_physics_step_enabled(false)
  , m_show_viewport(true)
  , m_show_imgui_demo(false)
  , m_show_implot_demo(false)
  , m_show_entity_editor(false)
  , m_renderer(nullptr)
{
    ASSERT(!get_global_context()->m_engine);
    get_global_context()->m_engine = this;

    // Seed the random number generator
    srand(static_cast<unsigned int>(GetTickCount64()));
}

GameEngine::~GameEngine()
{
}

void GameEngine::set_game(std::unique_ptr<AbstractGame>&& game_ptr)
{
    m_game = std::move(game_ptr);

    ASSERT(!get_global_context()->m_game);
    get_global_context()->m_game = m_game.get();
}

void GameEngine::set_window_title(std::string const& title_ref)
{
    m_window_title = title_ref;
}

bool GameEngine::startup()
{
    JONO_THREAD("MainThread");

    init_sub_systems();

    if (m_game)
    {
        ASSERTMSG(m_game, "No game has been setup! Make sure to first create a game instance before launching the engine!");
        if (m_game)
        {
            MEMORY_TAG(MemoryCategory::Game);
            m_game->configure_engine(m_engine_cfg);
        }
    }

    // Validate engine settings
    ASSERTMSG(!(m_engine_cfg.use_d2d && (m_engine_cfg.use_d3d && m_engine_cfg.msaa != MSAAMode::Off)), " Currently the engine does not support rendering D2D with MSAA because DrawText does not respond correctly!");

    s_main_thread_id = std::this_thread::get_id();

    // initialize d2d for WIC
    SUCCEEDED(CoInitializeEx(nullptr, COINITBASE_MULTITHREADED));

    // Setup our default overlays
    m_overlay_manager = std::make_shared<OverlayManager>();
    m_metrics_overlay = new MetricsOverlay(true);

    m_overlay_manager->register_overlay(m_metrics_overlay);
    m_overlay_manager->register_overlay(new RTTIDebugOverlay());
    m_overlay_manager->register_overlay(new ImGuiDemoOverlay());
    m_overlay_manager->register_overlay(new ImGuiAboutOverlay());

    struct InitTask : enki::IPinnedTask
    {
        InitTask(u32 thread_num)
          : IPinnedTask(thread_num) {}

        void Execute() override
        {
            LOG_INFO(System, "Initializing Task thread {}.", threadNum - 1);

            std::wstring name = fmt::format(L"TaskThread {}", threadNum - 1);
            ::SetThreadDescription(GetCurrentThread(), name.c_str());
            SUCCEEDED(::CoInitialize(NULL));
        }
    };
    ::SetThreadDescription(GetCurrentThread(), L"MainThread");

    enki::TaskScheduler* task_scheduler = get_global_context()->m_task_scheduler;
    std::vector<std::unique_ptr<InitTask>> tasks;
    for (u32 i = 1; i < task_scheduler->GetNumTaskThreads(); ++i)
    {
        tasks.push_back(std::make_unique<InitTask>(i));
        task_scheduler->AddPinnedTask(tasks.back().get());
    }
    task_scheduler->RunPinnedTasks();
    task_scheduler->WaitforAll();

    // Initialize the high precision timers
    m_frame_timer = std::make_unique<PrecisionTimer>();
    m_frame_timer->reset();

    m_input_manager = std::make_unique<InputManager>();
    m_input_manager->init();

    ASSERT(!get_global_context()->m_input_manager);
    get_global_context()->m_input_manager = m_input_manager.get();

    // Sound system
#if FEATURE_XAUDIO
    m_audio_system = std::make_unique<XAudioSystem>();
    m_audio_system->init();
#endif

#ifdef _DEBUG
    // Log out some test messages to make sure our logging is working
    LOG_VERBOSE(Unknown, "Test verbose message");
    LOG_INFO(Unknown, "Test info message");
    LOG_WARNING(Unknown, "Test warning message");
    LOG_ERROR(Unknown, "Test error message");
#endif

    // Kick-off the graphics thread
    m_graphics_thread.execute();

    m_graphics_device = std::make_unique<Graphics::GraphicsDevice>();
    if (!m_graphics_device->init())
    {
        FAILMSG("Failed to initialize the graphics device.");
        return false;
    }

    m_renderer = SharedPtr(new Graphics::Renderer());
    m_renderer->init(m_graphics_device->get_render_interface(), m_engine_cfg, m_game_cfg, m_command_line);

    // Game Initialization
    if (m_game)
    {
        MEMORY_TAG(MemoryCategory::Game);
        m_game->configure_game(m_game_cfg);
    }
    apply_game_cfg(m_game_cfg);

    {
        ImGui::SetAllocatorFunctions(
            [](size_t size, void*)
            {
                return std::malloc(size);
            },
            [](void* mem, void*)
            {
                return std::free(mem);
            });
        ImGui::CreateContext();
        ImPlot::CreateContext();
    }

    SDL_Init(SDL_INIT_EVERYTHING);

    if (!init_window())
    {
        MessageBoxA(NULL, "Open window failed", "error", MB_OK);
        return false;
    }

    m_renderer->init_for_window(m_window->get_native_handle());
    Graphics::init();

    m_viewport_width = m_renderer->get_drawable_width();
    m_viewport_height = m_renderer->get_drawable_height();
    m_viewport_pos = { 0.0f, 0.0f };

    TextureHandle::init_default();

    LOG_INFO(System, "Initialising worlds...");
    {
        m_world = std::make_shared<Framework::World>();
        m_world->init();

        m_render_world = std::make_shared<RenderWorld>();
        m_render_world->init();
    }
    LOG_INFO(System, "Finished initialising worlds.");

    {
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;

        ImGui::GetIO().FontDefault = nullptr;
        ImGui::GetIO().Fonts->AddFontFromFileTTF("Resources/Fonts/Roboto-Regular.ttf", 16.0f);

        // Set colors
        {
            ImVec4* colors = ImGui::GetStyle().Colors;
            colors[ImGuiCol_Text] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
            colors[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
            colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.06f, 0.06f, 0.94f);
            colors[ImGuiCol_ChildBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
            colors[ImGuiCol_PopupBg] = ImVec4(0.08f, 0.08f, 0.08f, 0.94f);
            colors[ImGuiCol_Border] = ImVec4(0.43f, 0.43f, 0.50f, 0.50f);
            colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
            colors[ImGuiCol_FrameBg] = ImVec4(0.33f, 0.33f, 0.33f, 0.54f);
            colors[ImGuiCol_FrameBgHovered] = ImVec4(0.98f, 0.57f, 0.26f, 0.40f);
            colors[ImGuiCol_FrameBgActive] = ImVec4(0.98f, 0.55f, 0.26f, 0.67f);
            colors[ImGuiCol_TitleBg] = ImVec4(0.04f, 0.04f, 0.04f, 1.00f);
            colors[ImGuiCol_TitleBgActive] = ImVec4(0.95f, 0.56f, 0.06f, 1.00f);
            colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.00f, 0.00f, 0.00f, 0.51f);
            colors[ImGuiCol_MenuBarBg] = ImVec4(0.14f, 0.14f, 0.14f, 1.00f);
            colors[ImGuiCol_ScrollbarBg] = ImVec4(0.02f, 0.02f, 0.02f, 0.53f);
            colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.31f, 0.31f, 0.31f, 1.00f);
            colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.41f, 0.41f, 0.41f, 1.00f);
            colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.51f, 0.51f, 0.51f, 1.00f);
            colors[ImGuiCol_CheckMark] = ImVec4(0.98f, 0.58f, 0.26f, 1.00f);
            colors[ImGuiCol_SliderGrab] = ImVec4(0.88f, 0.56f, 0.24f, 1.00f);
            colors[ImGuiCol_SliderGrabActive] = ImVec4(0.98f, 0.67f, 0.26f, 1.00f);
            colors[ImGuiCol_Button] = ImVec4(0.98f, 0.55f, 0.26f, 0.40f);
            colors[ImGuiCol_ButtonHovered] = ImVec4(0.98f, 0.60f, 0.26f, 1.00f);
            colors[ImGuiCol_ButtonActive] = ImVec4(0.87f, 0.59f, 0.05f, 1.00f);
            colors[ImGuiCol_Header] = ImVec4(1.00f, 0.60f, 0.00f, 0.65f);
            colors[ImGuiCol_HeaderHovered] = ImVec4(0.98f, 0.62f, 0.26f, 0.80f);
            colors[ImGuiCol_HeaderActive] = ImVec4(0.98f, 0.67f, 0.26f, 1.00f);
            colors[ImGuiCol_Separator] = ImVec4(0.43f, 0.43f, 0.50f, 0.50f);
            colors[ImGuiCol_SeparatorHovered] = ImVec4(0.75f, 0.37f, 0.10f, 0.78f);
            colors[ImGuiCol_SeparatorActive] = ImVec4(0.75f, 0.27f, 0.10f, 1.00f);
            colors[ImGuiCol_ResizeGrip] = ImVec4(0.98f, 0.57f, 0.26f, 0.20f);
            colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.98f, 0.55f, 0.26f, 0.67f);
            colors[ImGuiCol_ResizeGripActive] = ImVec4(0.98f, 0.60f, 0.26f, 0.95f);
            colors[ImGuiCol_Tab] = ImVec4(0.83f, 0.53f, 0.14f, 0.70f);
            colors[ImGuiCol_TabHovered] = ImVec4(0.99f, 0.78f, 0.58f, 1.00f);
            colors[ImGuiCol_TabActive] = ImVec4(1.00f, 0.56f, 0.00f, 0.86f);
            colors[ImGuiCol_TabUnfocused] = ImVec4(0.34f, 0.27f, 0.21f, 1.00f);
            colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.88f, 0.47f, 0.10f, 0.45f);
            colors[ImGuiCol_DockingPreview] = ImVec4(0.98f, 0.62f, 0.26f, 0.70f);
            colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
            colors[ImGuiCol_PlotLines] = ImVec4(0.61f, 0.61f, 0.61f, 1.00f);
            colors[ImGuiCol_PlotLinesHovered] = ImVec4(1.00f, 0.43f, 0.35f, 1.00f);
            colors[ImGuiCol_PlotHistogram] = ImVec4(0.90f, 0.70f, 0.00f, 1.00f);
            colors[ImGuiCol_PlotHistogramHovered] = ImVec4(1.00f, 0.60f, 0.00f, 1.00f);
            colors[ImGuiCol_TableHeaderBg] = ImVec4(0.19f, 0.19f, 0.20f, 1.00f);
            colors[ImGuiCol_TableBorderStrong] = ImVec4(0.31f, 0.31f, 0.35f, 1.00f);
            colors[ImGuiCol_TableBorderLight] = ImVec4(0.23f, 0.23f, 0.25f, 1.00f);
            colors[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
            colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.06f);
            colors[ImGuiCol_TextSelectedBg] = ImVec4(0.98f, 0.62f, 0.26f, 0.35f);
            colors[ImGuiCol_DragDropTarget] = ImVec4(1.00f, 1.00f, 0.00f, 0.90f);
            colors[ImGuiCol_NavHighlight] = ImVec4(0.98f, 0.65f, 0.26f, 1.00f);
            colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
            colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);
            colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.35f);
        }

        ImGui_ImplSDL2_InitForD3D(m_window->get_native_handle());

        // #TODO: Build ImGui on top of the RI abstraction instead
        get_ri()->init_imgui();
    }

#pragma region Box2D
    // Initialize Box2D
    // Define the gravity vector.
    b2Vec2 gravity(static_cast<f32>(m_gravity.x), static_cast<f32>(m_gravity.y));

    // Construct a world object, which will hold and simulate the rigid bodies.
    m_box2d_world = std::make_shared<b2World>(gravity);
    m_box2d_contact_filter = std::make_shared<b2ContactFilter>();

    m_box2d_world->SetContactFilter(m_box2d_contact_filter.get());
    m_box2d_world->SetContactListener(this);

#if FEATURE_D2D
    m_box2d_debug_renderer.SetFlags(b2Draw::e_shapeBit);
    m_box2d_debug_renderer.AppendFlags(b2Draw::e_centerOfMassBit);
    m_box2d_debug_renderer.AppendFlags(b2Draw::e_jointBit);
    m_box2d_debug_renderer.AppendFlags(b2Draw::e_pairBit);
    m_box2d_world->SetDebugDraw(&m_box2d_debug_renderer);
#endif
#pragma endregion

    // User defined functions for start of the game
    if (m_game)
    {
        MEMORY_TAG(MemoryCategory::Game);
        m_game->on_startup();
    }

    // Ensure world has default setup
    if (!get_render_world()->get_view_camera())
    {
        RenderWorldCameraRef camera = get_render_world()->create_camera();
        ImVec2 size = GameEngine::instance()->get_viewport_size();
        f32 const aspect = static_cast<f32>(size.x) / static_cast<f32>(size.y);
        f32 const near_plane = 5.0f;
        f32 const far_plane = 1000.0f;

        // Create Cam 1
        RenderWorldCamera::CameraSettings settings{};
        settings.aspect = aspect;
        settings.far_clip = far_plane;
        settings.near_clip = near_plane;
        settings.fov = hlslpp::radians(float1(60.0f));
        settings.projection_type = RenderWorldCamera::Projection::Perspective;
        camera->set_settings(settings);
        camera->set_view(float4x4::translation({ 0.0f, 1.5f, -25.0f }));
    }

    // Initialize our performance tracking
    Perf::initialize(m_renderer->get_raw_device());

    // Initialize our GPU timers
    for (u32 j = 0; j < std::size(m_gpu_timings); ++j)
    {
        m_gpu_timings[j] = Perf::Timer(m_renderer->get_raw_device());
    }

    // Wait until graphics stage is initialized
    m_graphics_thread.wait_for_stage(GraphicsThread::Stage::Running);
    m_signal_graphics_to_main.release();

    m_is_running = true;
    m_time_accum = 0.0;
    m_time_t = 0.0;

    return true;
}

void GameEngine::update(f64 dt)
{
    {
        JONO_EVENT("PollInput");

        Timer t{};
        t.start();
        // Process all window messages

        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            GameEngine::instance()->process_event(e);
        }

        MSG msg{};
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }

        t.stop();
        m_metrics_overlay->UpdateTimer(MetricsOverlay::Timer::EventHandlingCPU, t.get_time_in_ms());
    }

    // Running might have been updated by the windows message loop. Handle this here.
    if (!m_is_running)
    {
        m_graphics_thread.terminate();
        m_signal_main_to_graphics.release();
        return;
    }

    {
        // Execute the game simulation loop
        {
            JONO_EVENT("Simulation");
            f64 elapsed = dt;
            m_metrics_overlay->UpdateTimer(MetricsOverlay::Timer::FrameTime, static_cast<f32>(elapsed * 1000.0));

            m_time_accum += elapsed;
            m_time_t = 0.0;

            Timer t{};
            t.start();
            while (m_time_accum >= c_fixed_physics_timestep)
            {
                // Call the Game Tick method
                if (m_game)
                {
                    MEMORY_TAG(MemoryCategory::Game);
                    m_game->on_update(c_fixed_physics_timestep);
                }

                int32 velocity_iterations = 6;
                int32 position_iterations = 2;
                if (m_physics_step_enabled)
                {
                    m_box2d_world->Step(static_cast<f32>(c_fixed_physics_timestep), velocity_iterations, position_iterations);
                }

                // Step generates contact lists, pass to Listeners and clear the vector
                call_listeners();
                m_time_accum -= c_fixed_physics_timestep;
                m_time_t += c_fixed_physics_timestep;

                // Input manager update takes care of swapping the state
                m_input_manager->update();
            }
            t.stop();
            m_metrics_overlay->UpdateTimer(MetricsOverlay::Timer::GameUpdateCPU, static_cast<f32>(t.get_time_in_ms()));
        }

        // Run 2D rendering on the app thread, merely populates the 2D drawing data
        if (m_engine_cfg.use_d2d && !m_recreate_swapchain_requested)
        {
            render_d2d();
        }

        // Recreating the game viewport texture needs to happen before running IMGUI and the actual rendering
        {
            JONO_EVENT("DebugUI");
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplSDL2_NewFrame(nullptr);

            ImGui::NewFrame();

            build_editor_ui();

            if (m_game)
            {
                MEMORY_TAG(MemoryCategory::Debug);
                m_game->on_debug_ui();
            }
            m_overlay_manager->RenderOverlay();

            ImGui::EndFrame();
            ImGui::UpdatePlatformWindows();
            ImGui::Render();
        }
    }

    ResourceLoader::instance()->update();

    // First sync our game update to the RT
    m_signal_graphics_to_main.acquire();
    sync();
    m_signal_main_to_graphics.release();
}

void GameEngine::shutdown()
{
    m_graphics_thread.terminate();
    m_graphics_thread.wait_for_stage(GraphicsThread::Stage::Terminated);
    m_graphics_thread.join();

    // User defined code for exiting the game
    if (m_game)
    {
        MEMORY_TAG(MemoryCategory::Game);
        m_game->on_shutdown();
    }
    m_game.reset();

    // Make sure all tasks have finished before shutting down
    Tasks::get_scheduler()->WaitforAllAndShutdown();

    Perf::shutdown();

    ResourceLoader::instance()->unload_all();
    ResourceLoader::shutdown();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplSDL2_Shutdown();

    ImGui::DestroyContext();

    m_window.reset();
    SDL_Quit();

    // Teardown graphics resources and windows procedures
    {
        m_default_font.reset();

        Graphics::deinit();
        m_renderer->deinit();
        m_renderer = nullptr;

        m_graphics_device->shutdown();
        m_graphics_device = nullptr;

        ::CoUninitialize();
    }
}

bool GameEngine::init_sub_systems()
{
    // Create the IO first as our logging depends on creating the right folder
    {
        m_platform_io = IO::create();
        IO::set(m_platform_io);

        // Now we can start logging information and we mount our resources volume.
        m_platform_io->mount("Resources");

        get_global_context()->m_platform_io = m_platform_io.get();
    }

    Logger::create();
    Logger::instance()->init();

    // Load the engine config to decide what other sub systems are needed
    {
        constexpr char const* c_config_path = "res:/Config/Engine.cfg";
        constexpr char const* c_game_config_path = "res:/Config/Game.cfg";

        std::string config_path = m_platform_io->resolve_path(c_config_path);
        if (IO::IFileRef file = m_platform_io->open_file(config_path.c_str(), IO::Mode::Read); file)
        {
            u32 file_size = static_cast<u32>(file->get_size());
            char* data = new char[file_size];

            u32 bytes_read = file->read(data, file_size);

            SharedPtr<IFileStream> read_stream = SharedPtr<IFileStream>(new YamlStream(data, bytes_read));
            TypeManager* manager = get_global_context()->m_type_manager;
            manager->serialize_object("/Types/Core/EngineCfg", &m_engine_cfg, read_stream.get());
        }

        std::string game_config_path = m_platform_io->resolve_path(c_game_config_path);
        if (IO::IFileRef file = m_platform_io->open_file(game_config_path.c_str(), IO::Mode::Read); file)
        {
            u32 file_size = static_cast<u32>(file->get_size());
            char* data = new char[file_size];

            u32 bytes_read = file->read(data, file_size);

            SharedPtr<IFileStream> read_stream = SharedPtr<IFileStream>(new YamlStream(data, bytes_read));
            TypeManager* manager = get_global_context()->m_type_manager;
            manager->serialize_object("/Types/Core/GameCfg", &m_game_cfg, read_stream.get());
        }
    }

    ResourceLoader::create();

    // Initialize enkiTS
    GlobalContext* global_context = get_global_context();
    ASSERT(!global_context->m_task_scheduler);
    global_context->m_task_scheduler = Tasks::get_scheduler();
    global_context->m_task_scheduler->Initialize();

    return true;
}

bool GameEngine::init_window()
{
    m_window = std::make_unique<EngineWindow>();
    if (!m_window->create(m_game_cfg))
    {
        return false;
    }

    m_window_width = m_window->get_width();
    m_window_height = m_window->get_height();
    m_window_title = m_window->get_title();
    return true;
}

void GameEngine::deinit_sub_systems()
{
    TypeManager::shutdown();
}

void GameEngine::quit()
{
    m_is_running = false;
}

void GameEngine::set_physics_debug_rendering(bool is_enabled)
{
    m_debug_physics_rendering = is_enabled;
}

SDL_Window* GameEngine::get_window() const
{
    return m_window ? m_window->get_native_handle() : nullptr;
}

std::string GameEngine::get_window_title() const
{
    return m_window_title;
}

ImVec2 GameEngine::get_window_size() const
{
    return { static_cast<f32>(m_window_width), static_cast<f32>(m_window_height) };
}

ImVec2 GameEngine::get_viewport_size(int) const
{
    return { static_cast<f32>(m_viewport_width), static_cast<f32>(m_viewport_height) };
}

ImVec2 GameEngine::get_viewport_pos(int id) const
{
    UNREFERENCED_PARAMETER(id);
    SDL_Rect const* rect = SDL_GetWindowMouseRect(m_window->get_native_handle());
    return ImVec2(static_cast<f32>(m_viewport_pos.x) - rect->x, static_cast<f32>(m_viewport_pos.y) - rect->y);
}

int GameEngine::get_window_width() const
{
    return m_window_width;
}

int GameEngine::get_window_height() const
{
    return m_window_height;
}

bool GameEngine::want_capture_mouse() const
{
    return ImGui::GetIO().WantCaptureMouse;
}

bool GameEngine::want_capture_keyboard() const
{
    return ImGui::GetIO().WantCaptureKeyboard;
}

float2 GameEngine::get_mouse_pos_in_window() const
{
    SDL_Rect const* rect = SDL_GetWindowMouseRect(m_window->get_native_handle());
    return float2{ static_cast<f32>(m_input_manager->get_mouse_position().x), static_cast<f32>(m_input_manager->get_mouse_position().y) } - float2(static_cast<f32>(rect->x), static_cast<f32>(rect->y));
}

float2 GameEngine::get_mouse_pos_in_viewport() const
{
    float2 tmp = float2(m_input_manager->get_mouse_position());
    return float2{ static_cast<f32>(tmp.x), static_cast<f32>(tmp.y) } - m_viewport_pos;
}

void GameEngine::set_physics_step(bool enabled)
{
    m_physics_step_enabled = enabled;
}

bool GameEngine::is_viewport_focused() const
{
    return m_viewport_is_focused;
}

bool GameEngine::is_input_captured() const
{
    if (is_viewport_focused())
    {
        return false;
    }

    return ImGui::GetIO().WantCaptureMouse || ImGui::GetIO().WantCaptureKeyboard;
}

void GameEngine::apply_game_cfg(GameCfg& game_settings)
{
    m_window_width = game_settings.window_width;
    m_window_height = game_settings.window_height;
    m_window_title = game_settings.window_title;
    m_vsync_enabled = any(game_settings.window_flags & GameCfg::WindowFlags::EnableVSync);
}

void GameEngine::set_vsync_enabled(bool vsync)
{
    m_vsync_enabled = vsync;
}

bool GameEngine::get_vsync_enabled() const
{
    return m_vsync_enabled;
}

std::shared_ptr<OverlayManager> const& GameEngine::get_overlay_manager() const
{
    return m_overlay_manager;
}

// Input methods
void GameEngine::process_event(SDL_Event& e)
{
    // Route Windows messages to game engine member functions
    switch (e.type)
    {
        case SDL_WINDOWEVENT:
        {
            m_window->refresh_state();
            m_window_width = m_window->get_width();
            m_window_height = m_window->get_height();

            if (e.window.event == SDL_WINDOWEVENT_CLOSE)
            {
                GameEngine::instance()->quit();
                return;
            }
            else if (e.window.event == SDL_WINDOWEVENT_MAXIMIZED)
            {
                m_recreate_swapchain_requested = true;
            }
            else if (e.window.event == SDL_WINDOWEVENT_RESIZED)
            {
                m_window->refresh_state();
                m_window_width = m_window->get_width();
                m_window_height = m_window->get_height();
                m_recreate_swapchain_requested = true;
                return;
            }
        }
        break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if ((e.key.keysym.mod & KMOD_CTRL) && e.key.keysym.sym == SDLK_F9)
            {
                m_overlay_manager->SetVisible(!m_overlay_manager->GetVisible());
            }
            break;
    }

    bool handled = false;

    if (ImGui::GetCurrentContext() != nullptr)
    {
        bool want_imgui_capture = ImGui::GetIO().WantCaptureKeyboard ||
                                  ImGui::GetIO().WantCaptureMouse;

        if (want_imgui_capture)
        {
            ImGui_ImplSDL2_ProcessEvent(&e);
        }
    }

    if (!handled)
    {
        // Input manager doesn't consume the inputs
        handled |= m_input_manager->handle_events(e);
    }

    if (handled)
    {
        return;
    }
}

// Box2D overloads
void GameEngine::BeginContact(b2Contact* contact_ptr)
{
    b2Fixture* fix_a_ptr = contact_ptr->GetFixtureA();
    b2Fixture* fix_b_ptr = contact_ptr->GetFixtureB();

    ContactData contact_data;
    // fixture userdata is ActorPtr
    // body UserData is ContactlistenerPtr to call

    // is A a contactlistener?
    if (fix_a_ptr->GetBody()->GetUserData().pointer != 0)
    {
        // the object to call
        contact_data.contact_listener_ptr = fix_a_ptr->GetBody()->GetUserData();
        // the actor of this contactlistener
        contact_data.act_this_ptr = fix_a_ptr->GetUserData();
        // the other actor that made contact
        contact_data.act_other_ptr = fix_b_ptr->GetUserData();
        // check for removed actors, this method can be called from within the PhysicsActor destructor
        // when one of two overlapping actors is deleted
        if (contact_data.act_this_ptr.pointer && contact_data.act_other_ptr.pointer)
        {
            // store in caller list
            m_box2d_begin_contact_data.push_back(contact_data);
        }
    }

    // is B a contactlistener?
    if (fix_b_ptr->GetBody()->GetUserData().pointer)
    {
        // the object to call
        contact_data.contact_listener_ptr = fix_b_ptr->GetBody()->GetUserData();
        // the actor of this contactlistener
        contact_data.act_this_ptr = fix_b_ptr->GetUserData();
        // the other actor that made contact
        contact_data.act_other_ptr = fix_a_ptr->GetUserData();
        // check for removed actors, this method can be called from within the PhysicsActor destructor
        // when one of two overlapping actors is deleted
        if (contact_data.act_this_ptr.pointer && contact_data.act_other_ptr.pointer)
        {
            // store in caller list
            m_box2d_begin_contact_data.push_back(contact_data);
        }
    }
}

void GameEngine::EndContact(b2Contact* contact_ptr)
{
    b2Fixture* fix_a_ptr = contact_ptr->GetFixtureA();
    b2Fixture* fix_b_ptr = contact_ptr->GetFixtureB();

    ContactData contact_data;
    // fixture userdata is ActorPtr
    // body UserData is ContactlistenerPtr to call

    // is A a contactlistener?
    if (fix_a_ptr->GetBody()->GetUserData().pointer)
    {
        // the object to call
        contact_data.contact_listener_ptr = fix_a_ptr->GetBody()->GetUserData();
        // the actor of this contactlistener
        contact_data.act_this_ptr = fix_a_ptr->GetUserData();
        // the other actor that made contact
        contact_data.act_other_ptr = fix_b_ptr->GetUserData();
        // check for removed actors, this method can be called from within the PhysicsActor destructor
        // when one of two overlapping actors is deleted
        if (contact_data.act_this_ptr.pointer && contact_data.act_other_ptr.pointer)
        {
            // store in caller list
            m_box2d_end_contact_data.push_back(contact_data);
        }
    }

    // is B a contactlistener?
    if (fix_b_ptr->GetBody()->GetUserData().pointer)
    {
        // the object to call
        contact_data.contact_listener_ptr = fix_b_ptr->GetBody()->GetUserData();
        // the actor of this contactlistener
        contact_data.act_this_ptr = fix_b_ptr->GetUserData();
        // the other actor that made contact
        contact_data.act_other_ptr = fix_a_ptr->GetUserData();
        // check for removed actors, this method can be called from within the PhysicsActor destructor
        // when one of two overlapping actors is deleted
        if (contact_data.act_this_ptr.pointer && contact_data.act_other_ptr.pointer)
        {
            // store in caller list
            m_box2d_end_contact_data.push_back(contact_data);
        }
    }
}

void GameEngine::PreSolve(b2Contact*, b2Manifold const*)
{
}

void GameEngine::PostSolve(b2Contact* contact_ptr, b2ContactImpulse const* impulse_ptr)
{
    b2Fixture* fix_a_ptr = contact_ptr->GetFixtureA();
    b2Fixture* fix_b_ptr = contact_ptr->GetFixtureB();

    ImpulseData impulse_data;
    impulse_data.contact_listener_a_ptr = fix_a_ptr->GetBody()->GetUserData();
    impulse_data.contact_listener_b_ptr = fix_b_ptr->GetBody()->GetUserData();
    impulse_data.act_a_ptr = reinterpret_cast<void*>(fix_a_ptr->GetUserData().pointer);
    impulse_data.act_b_ptr = reinterpret_cast<void*>(fix_b_ptr->GetUserData().pointer);

    // normalImpulses[1] seems to be always 0, add them up
    if (impulse_ptr->count > 0)
    {
        impulse_data.impulse_a = impulse_ptr->normalImpulses[0];
    }
    if (impulse_ptr->count > 1)
    {
        impulse_data.impulse_b = impulse_ptr->normalImpulses[1];
    }

    f64 sum = impulse_data.impulse_a + impulse_data.impulse_b;
    impulse_data.impulse_a = impulse_data.impulse_b = sum;

    if (sum > 0.00001)
    {
        m_box2d_impulse_data.push_back(impulse_data);
    }
}

void GameEngine::call_listeners()
{
    // begin contact
    for (size_t i = 0; i < m_box2d_begin_contact_data.size(); i++)
    {
        ContactListener* contact_listener_ptr = reinterpret_cast<ContactListener*>(m_box2d_begin_contact_data[i].contact_listener_ptr.pointer);
        contact_listener_ptr->BeginContact(
            reinterpret_cast<PhysicsActor*>(m_box2d_begin_contact_data[i].act_this_ptr.pointer),
            reinterpret_cast<PhysicsActor*>(m_box2d_begin_contact_data[i].act_other_ptr.pointer));
    }
    m_box2d_begin_contact_data.clear();

    // end contact
    for (size_t i = 0; i < m_box2d_end_contact_data.size(); i++)
    {
        ContactListener* contact_listener_ptr = reinterpret_cast<ContactListener*>(m_box2d_end_contact_data[i].contact_listener_ptr.pointer);
        contact_listener_ptr->EndContact(
            reinterpret_cast<PhysicsActor*>(m_box2d_end_contact_data[i].act_this_ptr.pointer),
            reinterpret_cast<PhysicsActor*>(m_box2d_end_contact_data[i].act_other_ptr.pointer));
    }
    m_box2d_end_contact_data.clear();

    // impulses
    for (size_t i = 0; i < m_box2d_impulse_data.size(); i++)
    {
        ContactListener* contact_listener_a_ptr = reinterpret_cast<ContactListener*>(m_box2d_impulse_data[i].contact_listener_a_ptr.pointer);
        ContactListener* contact_listener_b_ptr = reinterpret_cast<ContactListener*>(m_box2d_impulse_data[i].contact_listener_b_ptr.pointer);
        if (contact_listener_a_ptr != nullptr)
        {
            contact_listener_a_ptr->ContactImpulse(reinterpret_cast<PhysicsActor*>(m_box2d_impulse_data[i].act_a_ptr), m_box2d_impulse_data[i].impulse_a);
        }
        if (contact_listener_b_ptr != nullptr)
        {
            contact_listener_b_ptr->ContactImpulse(reinterpret_cast<PhysicsActor*>(m_box2d_impulse_data[i].act_b_ptr), m_box2d_impulse_data[i].impulse_b);
        }
    }
    m_box2d_impulse_data.clear();
}

void GameEngine::sync()
{
    m_graphics_thread.sync();

    // Update the old app thread parameters
    m_recreate_swapchain_requested = false;
}

// String helpers for hlsl types
template <>
struct fmt::formatter<float4x4> : formatter<string_view>
{
    constexpr auto parse(format_parse_context& ctx) -> decltype(ctx.begin())
    {
        auto it = ctx.begin();
        ++it;
        return it;
    }

    template <typename FormatContext>
    constexpr auto format(hlslpp::float4x4 const& m, FormatContext& ctx)
    {
        return fmt::format_to(ctx.out(),
            "[{:.1f} {:.1f} {:.1f} {:.1f}, {:.1f} {:.1f} {:.1f} {:.1f}, {:.1f} {:.1f} {:.1f} {:.1f}, {:.1f} {:.1f} {:.1f} {:.1f}]",
            m.f32_128_0[0],
            m.f32_128_0[1],
            m.f32_128_0[2],
            m.f32_128_0[3],
            m.f32_128_1[0],
            m.f32_128_1[1],
            m.f32_128_1[2],
            m.f32_128_1[3],
            m.f32_128_2[0],
            m.f32_128_2[1],
            m.f32_128_2[2],
            m.f32_128_2[3],
            m.f32_128_3[0],
            m.f32_128_3[1],
            m.f32_128_3[2],
            m.f32_128_3[3]);
    }
};

void GameEngine::build_editor_ui()
{
    MEMORY_TAG(MemoryCategory::Debug);

    static ImGuiID s_viewport_dock_id;
    static ImGuiID s_property_dock_id;
    static ImGuiID s_debug_log_dock_id;
    static ImGuiID s_dock_space_id = ImGui::GetID("Dockspace##Root");

    ImGuiWindowFlags window_flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    {
        ImGui::SetNextWindowPos(viewport->WorkPos);

        ImVec2 work_size = ImVec2(viewport->WorkSize.x, viewport->WorkSize.y);
        ImGui::SetNextWindowSize(work_size);
        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
        window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
    }

    ImGui::Begin(c_root_imgui_id, nullptr, window_flags);
    ImGui::PopStyleVar(3);

    if (ImGui::DockBuilderGetNode(s_dock_space_id) == nullptr)
    {
        ImGui::DockBuilderRemoveNode(s_dock_space_id);
        ImGui::DockBuilderAddNode(s_dock_space_id, static_cast<u32>(ImGuiDockNodeFlags_DockSpace) | static_cast<u32>(ImGuiDockNodeFlags_PassthruCentralNode));
        ImGui::DockBuilderSetNodeSize(s_dock_space_id, viewport->Size);

        ImGuiID dock_main = s_dock_space_id;
        s_debug_log_dock_id = ImGui::DockBuilderSplitNode(dock_main, ImGuiDir_Down, 0.25f, nullptr, &dock_main);
        s_property_dock_id = ImGui::DockBuilderSplitNode(dock_main, ImGuiDir_Right, 0.25f, nullptr, &dock_main);
        s_viewport_dock_id = dock_main;

        m_property_dock_id = s_property_dock_id;

        ImGui::DockBuilderFinish(dock_main);
    }
    ImGui::DockSpace(s_dock_space_id);

    build_menu_bar_ui();
    build_viewport_ui(&s_viewport_dock_id);
    build_debug_log_ui(&s_debug_log_dock_id);
    build_content_browser_ui(&s_debug_log_dock_id);

    if (m_show_implot_demo)
    {
        ImPlot::ShowDemoWindow(&m_show_implot_demo);
    }

    ImGui::End();
}

void GameEngine::build_debug_log_ui(ImGuiID* dock_id)
{
    if (!DebugLog::s_Show)
    {
        return;
    }

    DebugLog::Build(dock_id);
}

void GameEngine::build_viewport_ui(ImGuiID* dock_id)
{
    if (!m_show_viewport)
    {
        return;
    }

    if (dock_id && (*dock_id != 0))
    {
        ImGui::SetNextWindowDockID(*dock_id, ImGuiCond_Once);
    }
    if (ImGui::Begin("Viewport##GameViewport", &m_show_viewport))
    {
        ImGui::SetCursorPos(ImVec2(0, 0));

        static ImVec2 s_vp_size = ImGui::GetContentRegionAvail();
        static ImVec2 s_vp_pos = ImGui::GetWindowContentRegionMin();
        ImVec2 current_size = ImGui::GetContentRegionAvail();

        ImVec2 v_min = ImGui::GetWindowContentRegionMin();

        m_viewport_is_focused = ImGui::IsWindowHovered();

        if (s_vp_size.x != current_size.x || s_vp_size.y != current_size.y || s_vp_pos.x != v_min.x || s_vp_pos.y != v_min.y)
        {
            LOG_VERBOSE(Graphics, "Viewport resize detected! From {}x{} to {}x{}", current_size.x, current_size.y, s_vp_size.x, s_vp_size.y);

            // Update the viewport sizes
            s_vp_size = current_size;
            s_vp_pos = v_min;
            m_viewport_width = static_cast<u32>(s_vp_size.x);
            m_viewport_height = static_cast<u32>(s_vp_size.y);
            m_viewport_pos = float2(s_vp_pos.x, s_vp_pos.y);

            m_renderer->update_viewport(static_cast<u32>(v_min.x), static_cast<u32>(v_min.y), static_cast<u32>(s_vp_size.x), static_cast<u32>(s_vp_size.y));
        }

        // Draw the actual scene image
        ImVec2 max_uv = {};
        max_uv.x = s_vp_size.x / m_renderer->get_drawable_width();
        max_uv.y = s_vp_size.y / m_renderer->get_drawable_height();

        m_viewport_pos = float2(ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().y);
        ImGui::Image(get_ri()->get_raw_srv(m_renderer->get_raw_output_non_msaa_srv()), s_vp_size, ImVec2(0, 0), max_uv);

        get_overlay_manager()->RenderViewport();
    }
    ImGui::End();
}

void GameEngine::build_content_browser_ui(ImGuiID* dock_id)
{
    if (ContentBrowser::s_Show)
    {
        ContentBrowser::Build(dock_id);
    }
}

void GameEngine::build_menu_bar_ui()
{
    if (ImGui::BeginMenuBar())
    {
        if (m_build_menu)
        {
            m_build_menu(BuildMenuOrder::First);
        }

        if (ImGui::BeginMenu("Windows"))
        {
            if (ImGui::MenuItem("[DEMO] ImPlot"))
            {
                m_show_implot_demo = !m_show_implot_demo;
            }

            if (ImGui::MenuItem("Debug Log"))
            {
                DebugLog::s_Show = !DebugLog::s_Show;
            }

            if (ImGui::MenuItem("Content Browser"))
            {
                ContentBrowser::s_Show = !ContentBrowser::s_Show;
            }
            if (ImGui::MenuItem("Viewport"))
            {
                m_show_viewport = !m_show_viewport;
            }
            if (ImGui::MenuItem("Entity Editor"))
            {
                m_show_entity_editor = !m_show_entity_editor;
                if (auto editor = get_overlay_manager()->get_overlay("EntityEditor"))
                {
                    get_overlay_manager()->get_overlay("EntityDebugOverlay")->SetVisible(m_show_entity_editor);
                }
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Overlays"))
        {
            if (ImGui::IsItemClicked())
            {
                get_overlay_manager()->SetVisible(!get_overlay_manager()->GetVisible());
            }

            for (auto overlay : get_overlay_manager()->get_overlays())
            {
                bool enabled = overlay->GetVisible();
                if (ImGui::Checkbox(fmt::format("##{}", overlay->GetName()).c_str(), &enabled))
                {
                    overlay->SetVisible(enabled);
                }

                ImGui::SameLine();
                if (ImGui::MenuItem(overlay->GetName()))
                {
                    overlay->SetVisible(!overlay->GetVisible());
                }
            }
            ImGui::EndMenu();
        }

        if (m_build_menu)
        {
            m_build_menu(BuildMenuOrder::Last);
        }

        ImGui::EndMenuBar();
    }
}

int GameEngine::run(HINSTANCE h_instance, Cli::CommandLine const& cmd_line, int cmd_show, std::unique_ptr<AbstractGame>&& game)
{
    UNREFERENCED_PARAMETER(h_instance);
    UNREFERENCED_PARAMETER(cmd_show);

#if defined(DEBUG) | defined(_DEBUG)
    // notify user if heap is corrupt
    HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);

    // Enable run-time memory leak check for debug builds.
    typedef HRESULT(__stdcall * f_ptr)(IID const&, void**);
    HMODULE dxgidebug = LoadLibraryEx(L"dxgidebug.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    IDXGIDebug* p_dxgi_debug = nullptr;
    if (dxgidebug)
    {
        f_ptr const dxgi_get_debug_interface = reinterpret_cast<f_ptr>(GetProcAddress(dxgidebug, "DXGIGetDebugInterface"));
        assert(dxgi_get_debug_interface);

        dxgi_get_debug_interface(__uuidof(IDXGIDebug), reinterpret_cast<void**>(&p_dxgi_debug));
    }
#endif

    int result = 0;

    EngineLoop loop = EngineLoop(game->get_type()->m_path);
    result = loop.run(cmd_line);

#if defined(DEBUG) | defined(_DEBUG)
    if (p_dxgi_debug)
    {
        p_dxgi_debug->ReportLiveObjects(DXGI_DEBUG_ALL, DXGI_DEBUG_RLO_DETAIL);
    }
    Helpers::safe_release(p_dxgi_debug);
#endif
    return result;
}

void GameEngine::render_d2d()
{
#if FEATURE_2D
    // #TODO: Revisit thread safety here. Remove engine->m_default_font

    GameEngine* engine = this;
    Graphics::Renderer* renderer = engine->m_renderer.get();

    // Plan to modernize the 2D and deprecate Direct2D
    // 1. Collect all the draw commands in buffers and capture the required data
    // 2. during end_paint 'flush' draw commands and create required vertex buffers
    // 3. Execute each draw command binding the right buffers and views
    if (!m_d2d_render_context.is_valid())
    {
        m_d2d_render_context = SharedPtr(new Graphics::D2DRenderContext());
    }

    Graphics::D2DRenderContext& context = *m_d2d_render_context;
    context.begin_paint(renderer, renderer->get_raw_d2d_factory(), renderer->get_2d_draw_ctx(), renderer->get_2d_color_brush(), engine->m_default_font.get());

    // make sure the view matrix is taken in account
    context.set_world_matrix(float4x4::identity());

    {
        if (engine->m_game)
        {
            MEMORY_TAG(MemoryCategory::Game);
            engine->m_game->on_paint_2d(context);
        }
    }

    // draw Box2D debug rendering
    // http://www.iforce2d.net/b2dtut/debug-draw
    if (m_debug_physics_rendering)
    {
        // dimming rect in screenspace
        context.set_world_matrix(float4x4::identity());
        float4x4 mat_view = context.get_view_matrix();
        context.set_view_matrix(float4x4::identity());
        context.set_color(MK_COLOR(0, 0, 0, 127));
        context.fill_rect(0, 0, static_cast<int>(get_window_size().x), static_cast<int>(get_window_size().y));
        context.set_view_matrix(mat_view);

        engine->m_box2d_debug_renderer.set_draw_ctx(&context);
        engine->m_box2d_world->DebugDraw();
        engine->m_box2d_debug_renderer.set_draw_ctx(nullptr);
    }

    bool result = context.end_paint();

    // if drawing failed, terminate the game
    if (!result)
    {
        FAILMSG("Something went wrong drawing D2D elements. Crashing the game...");
        engine->m_is_running = false;
    }
#endif
}

#ifdef ENGINE_DLL
BOOL WINAPI DllMain(
    HINSTANCE h_inst_dll,
    DWORD reason,
    LPVOID lp_reserved)
{
    UNREFERENCED_PARAMETER(h_inst_dll);
    UNREFERENCED_PARAMETER(lp_reserved);

    switch (reason)
    {
        case DLL_PROCESS_ATTACH:
            OutputDebugString(L"GameEngine::ProcessAttach\n");
            break;
        case DLL_THREAD_ATTACH:
            OutputDebugString(L"GameEngine::ThreadAttach\n");
            break;
        case DLL_THREAD_DETACH:
            OutputDebugString(L"GameEngine::ThreadDetach\n");
            break;
        case DLL_PROCESS_DETACH:
            OutputDebugString(L"GameEngine::ProcessDetach\n");
            break;
    }

    return TRUE;
}
#endif
