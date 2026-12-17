#include "pathfindingtest.pch.h"
#include "PathFindingGame.h"
#include "Engine/Bitmap.h"
#include "Engine/GameEngine.h"
#include "InputManager.h"
#include "graphics/ShaderCache.h"

#include <queue>

REGISTER_TYPE("/Types/Games/PathFindingGame", PathFindingGame);
SERIALIZE_FN(PathFindingGame) {}

static u32 s_counter = 0;
static f32 s_time = 0.0f;

NavPathGrid construct_grid_from_pos(NavGrid& grid, u32 x0, u32 y0)
{
    JONO_EVENT();
    NavPathGrid temp = NavPathGrid::from(grid);
    u32 width = grid.width;
    u32 idx = x0 + y0 * width;

    // Add start to frontier
    std::queue<NavCell*> frontier;
    std::set<NavCell*> reached;
    frontier.push(&temp.m_cells[idx]);
    reached.insert(&temp.m_cells[idx]);

    while (!frontier.empty())
    {
        // Get the first in the frontier queue
        NavCell* current = frontier.front();
        frontier.pop();

        // Retrieve all neighbours and, if neighbour not in reached consider this next iteration in frontier
        std::vector<NavCell*> const& neighbours = current->neighbours;
        for (NavCell* n : neighbours)
        {
            if (n->passable && reached.find(n) == reached.end())
            {
                n->previous = current;

                frontier.push(n);
                reached.insert(n);
            }
        }
    }

    return temp;
}

void PathFindingGame::configure_engine(EngineCfg& settings)
{
    settings.msaa = MSAAMode::Msaa4x;
    settings.use_d3d = false;
}

void PathFindingGame::configure_game(GameCfg& settings)
{
    settings.window_width = 1280;
    settings.window_height = 720;
    // settings.window_title = "Sample: PathFinding";
}

void PathFindingGame::on_startup()
{
    // Setup the navigation grid
    m_grid.cell_size = 50.0f;
    m_grid.width = 10;
    m_grid.height = 10;
    m_grid.cells.resize(m_grid.width * m_grid.height);
    for (u32 i = 0; i < u32(m_grid.cells.size()); ++i)
    {
        int x = i % m_grid.width;
        int y = i / m_grid.height;

        m_grid.cells[i].idx = i;
        m_grid.cells[i].centre = (m_grid.cell_size / 2.0f) + float2{ x * m_grid.cell_size, y * m_grid.cell_size };
    }

    // Setup the grid
    get_cell(m_grid, 0, 3)->passable = false;
    get_cell(m_grid, 1, 3)->passable = false;
    get_cell(m_grid, 2, 3)->passable = false;
    get_cell(m_grid, 3, 3)->passable = false;
    get_cell(m_grid, 4, 3)->passable = false;
    get_cell(m_grid, 5, 3)->passable = false;
    get_cell(m_grid, 6, 3)->passable = false;

    get_cell(m_grid, 3, 6)->passable = false;
    get_cell(m_grid, 4, 6)->passable = false;
    get_cell(m_grid, 5, 6)->passable = false;
    get_cell(m_grid, 6, 6)->passable = false;
    get_cell(m_grid, 8, 6)->passable = false;
    get_cell(m_grid, 7, 6)->passable = false;
    get_cell(m_grid, 9, 6)->passable = false;

    m_nav_grid = construct_grid_from_pos(m_grid, m_start.x, m_start.y);

    m_start = float2(0.0);
    m_end = float2(9, 9);

    m_view_translation = float3(0.0, 0.0, 0.0);

    m_bitmap = Bitmap::load("res:/Bitmaps/Player/player_tilesheet.png");
}

void PathFindingGame::on_shutdown()
{
}

void PathFindingGame::on_update(f64 delta_time)
{
    JONO_EVENT();

    if (!GameEngine::instance()->is_input_captured())
    {
        InputManager* input = get_global_context()->m_input_manager;

        float2 pos = GameEngine::instance()->get_mouse_pos_in_viewport();
        float4x4 view = hlslpp::mul(float4x4::translation(-m_view_translation), float4x4::scale(m_zoom));

        pos = hlslpp::mul(hlslpp::inverse(view), float4(pos, 0.4f, 1.0f)).xy;

        float2 world_pos = m_view_translation.xy + pos;
        float2 grid_pos = world_pos / m_grid.cell_size;
        grid_pos = hlslpp::clamp(grid_pos, float2(0, 0), float2(m_grid.width, m_grid.height));

        if (input->is_key_down(KeyCode::LShift) && input->is_mouse_button_pressed(SDL_BUTTON_LEFT))
        {
            m_start = uint2(u32(grid_pos.x), u32(grid_pos.y));
            m_nav_grid = construct_grid_from_pos(m_grid, m_start.x, m_start.y);
        }
        else if (input->is_key_down(KeyCode::LControl) && input->is_mouse_button_pressed(SDL_BUTTON_LEFT))
        {
            m_end = uint2(u32(grid_pos.x), u32(grid_pos.y));
        }
        else if (input->is_key_down(KeyCode::LAlt) && input->is_mouse_button_pressed(SDL_BUTTON_LEFT))
        {
            if (auto cell = get_cell(m_grid, u32(grid_pos.x), u32(grid_pos.y)); cell)
            {
                cell->passable = !cell->passable;
            }
            m_nav_grid = construct_grid_from_pos(m_grid, m_start.x, m_start.y);
        }
        else if (input->is_mouse_button_down(SDL_BUTTON_LEFT))
        {
            int2 delta = input->get_mouse_delta();
            m_view_translation -= float3(delta, 0.0f);
        }

        if (f32 scroll = input->get_scroll_delta(); scroll != 0.0f)
        {
            m_zoom += scroll * 0.05f;
        }

        if (input->is_key_down(KeyCode::Right))
        {
            m_view_translation.x += 10.0f;
        }
        if (input->is_key_down(KeyCode::Left))
        {
            m_view_translation.x -= 10.0f;
        }
        if (input->is_key_down(KeyCode::Up))
        {
            m_view_translation.y -= 10.0f;
        }
        if (input->is_key_down(KeyCode::Down))
        {
            m_view_translation.y += 10.0f;
        }

        if (input->is_key_pressed(KeyCode::R) && input->is_key_down(KeyCode::LControl))
        {
            GameEngine::instance()->reload_all_shaders();
        }
    }

    s_time -= (f32)delta_time;
    if (s_time < 0.0f)
    {
        s_counter = (s_counter + 1) % 2;
        s_time = 0.25f;
    }
}

void PathFindingGame::on_debug_ui()
{
    ImGui::Begin("PathFindingGame");

    u32 tmp[2] = { m_start.x, m_start.y };
    if (ImGui::InputScalarN("Start", ImGuiDataType_U32, &tmp, 2))
    {
        m_start = { tmp[0], tmp[1] };
    }

    tmp[0] = m_end.x;
    tmp[1] = m_end.y;
    if (ImGui::InputScalarN("End", ImGuiDataType_U32, &tmp, 2))
    {
        m_end = { tmp[0], tmp[1] };
    }

    ImGui::End();
}
