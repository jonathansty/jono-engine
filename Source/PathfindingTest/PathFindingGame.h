#pragma once

#include "Engine/AbstractGame.h"
#include "Engine/Bitmap.h"
#include "Engine/graphics/ShaderTypes.h"

struct NavGridCell
{
    u32 idx = u32(-1);

    float2 centre = float2(0, 0);
    bool passable = true;
};

struct NavGrid
{
    // Dimensions of the grid
    u32 width;
    u32 height;

    f32 cell_size;

    std::vector<NavGridCell> cells;
};

inline NavGridCell* get_cell(NavGrid& grid, u32 x, u32 y)
{
    if (x >= 0 && x < grid.width && y >= 0 && y < grid.height)
    {
        return &grid.cells[x + y * grid.width];
    }
    return nullptr;
}

struct NavCell
{
    bool reached = false;

    bool passable = true;

    // index to previously visited cell
    NavCell* previous = nullptr;

    // Reference neighbouring cell indices
    std::vector<NavCell*> neighbours;
};

// Intermediate grid state. Each cell idx maps to an index in the original grid
struct NavPathGrid
{
    // Cell storage
    std::vector<NavCell> m_cells;

    NavCell* get_cell(u32 idx)
    {
        if (idx >= 0 && idx < m_cells.size())
            return &m_cells[idx];

        return nullptr;
    }

    NavCell* get_cell(u32 x, u32 y)
    {
        if (x >= 0 && x < m_width && y >= 0 && y < m_height)
        {
            return &m_cells[x + y * m_width];
        }
        return nullptr;
    }

    u32 get_cell_idx(NavCell const* c) const
    {
        return u32(c - m_cells.data());
    }

    NavCell* find_path(u32 x, u32 y)
    {
        NavCell* c = get_cell(x + y * m_width);
        if (c && c->previous != nullptr)
        {
            return c;
        }

        return nullptr;
    }

    void setup_links(NavGrid const& grid, bool diagonals = false)
    {
        // Hookup neighbours
        for (u32 i = 0; i < m_cells.size(); ++i)
        {
            u32 x = i % m_width;
            u32 y = i / m_width;

            NavCell& current = m_cells[i];

            // Copy from grid to nav cell
            current.passable = grid.cells[i].passable;

            // Horizontal
            if (NavCell* c = get_cell(x - 1, y))
                current.neighbours.push_back(c);
            if (NavCell* c = get_cell(x + 1, y))
                current.neighbours.push_back(c);

            // Vertical
            if (NavCell* c = get_cell(x, y + 1))
                current.neighbours.push_back(c);
            if (NavCell* c = get_cell(x, y - 1))
                current.neighbours.push_back(c);

            // Diagonal
            if (diagonals)
            {
                if (NavCell* c = get_cell(x - 1, y - 1))
                    current.neighbours.push_back(c);
                if (NavCell* c = get_cell(x - 1, y + 1))
                    current.neighbours.push_back(c);

                if (NavCell* c = get_cell(x + 1, y - 1))
                    current.neighbours.push_back(c);
                if (NavCell* c = get_cell(x + 1, y + 1))
                    current.neighbours.push_back(c);
            }
        }
    }

    static NavPathGrid from(NavGrid const& grid)
    {
        NavPathGrid result{};
        u32 size = u32(grid.cells.size());

        result.m_width = grid.width;
        result.m_height = grid.height;
        result.m_cells.resize(size);

        result.setup_links(grid);

        return result;
    }

    u32 m_width;
    u32 m_height;
};

class PathFindingGame : public AbstractGame
{
public:
    CLASS(PathFindingGame, AbstractGame);

    void configure_engine(EngineCfg&) override;

    void configure_game(GameCfg& game_settings) override;

    void on_startup() override;

    void on_shutdown() override;

    void on_update(f64 delta_time) override;

    void on_debug_ui() override;

private:
    std::unique_ptr<Bitmap> m_bitmap;

    float3 m_view_translation;
    f32 m_zoom = 1.0f;

    uint2 m_start;
    uint2 m_end;

    NavGrid m_grid;
    NavPathGrid m_nav_grid;
};