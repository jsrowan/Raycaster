#include <cmath>
#include <algorithm>

#include "Game.h"

namespace
{
    constexpr int MAP_WIDTH = 24;
    constexpr int MAP_HEIGHT = 24;
    constexpr float FOV = 0.66f;

    // 0: empty space
    // other values > 0 indicate wall textures
    char g_map[MAP_HEIGHT][MAP_WIDTH] = {
        {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,2,2,2,2,2,0,0,0,0,3,0,3,0,3,0,0,0,1},
        {1,0,0,0,0,0,2,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,2,0,0,0,2,0,0,0,0,3,0,0,0,3,0,0,0,1},
        {1,0,0,0,0,0,2,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,2,2,0,2,2,0,0,0,0,3,0,3,0,3,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,4,4,4,4,4,4,4,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,4,0,4,0,0,0,0,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,4,0,0,0,0,5,0,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,4,0,4,0,0,0,0,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,4,0,4,4,4,4,4,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,4,4,4,4,4,4,4,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
        {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1}
    };
}

Game::Game() :
    m_pos(22.0f, 12.0f), m_dir(-1.0f, 0.0f), m_plane(0.0f, FOV)
{
}

void Game::Update(const StepTimer& timer)
{
    m_plane.x = FOV * m_dir.y;
    m_plane.y = -FOV * m_dir.x;
}

void Game::Render(const StepTimer& timer, Framebuffer& fb)
{
    float w = fb.Width();
    float h = fb.Height();

    // Perform a ray-cast for each vertical stripe
    for (int x = 0; x < fb.Width(); ++x)
    {
        // Position on the camera plane in [-1, 1]
        float cameraX = 2.0f * x / w - 1.0f;
        float rayX = m_dir.x + m_plane.x * cameraX;
        float rayY = m_dir.y + m_plane.y * cameraX;

        // DDA algorithm setup
        int mapX = static_cast<int>(m_pos.x);
        int mapY = static_cast<int>(m_pos.y);
        float deltaX = (rayX == 0.0f) ? FLT_MAX : fabsf(1.0f / rayX);
        float deltaY = (rayY == 0.0f) ? FLT_MAX : fabsf(1.0f / rayY);

        // Compute step sizes for DDA
        int stepX, stepY;
        float sideDistX, sideDistY;
        if (rayX < 0.0f)
        {
            stepX = -1;
            sideDistX = (m_pos.x - mapX) * deltaX;
        }
        else
        {
            stepX = 1;
            sideDistX = (mapX + 1.0f - m_pos.x) * deltaX;
        }
        if (rayY < 0.0f)
        {
            stepY = -1;
            sideDistY = (m_pos.y - mapY) * deltaY;
        }
        else
        {
            stepY = 1;
            sideDistY = (mapY + 1.0f - m_pos.y) * deltaY;
        }

        // Main DDA loop
        int hit = 0, side = 0;
        while (hit == 0)
        {
            // Jump to the next map square
            if (sideDistX < sideDistY)
            {
                sideDistX += deltaX;
                mapX += stepX;
                side = 0;
            }
            else
            {
                sideDistY -= deltaY;
                mapY += stepY;
                side = 1;
            }
            hit = g_map[mapY][mapX];
        }

        // Calculate perpendicular distance to the wall
        float perpWallDist = (side == 0) ? (sideDistX - deltaX) : (sideDistY - deltaY);

        // Compute the line height to draw
        int lineHalfHeight = static_cast<int>(h / perpWallDist) / 2;
        int drawStart = std::max(0, fb.Height() / 2 - lineHalfHeight);
        int drawEnd = std::min(fb.Height() - 1, fb.Height() / 2 + lineHalfHeight);
    }

    for (int y = 0; y < fb.Height(); ++y)
    {
        for (int x = 0; x < fb.Width(); ++x)
        {
            fb(y, x) = {
                static_cast<uint8_t>(x),
                static_cast<uint8_t>(y),
                static_cast<uint8_t>(x + y),
                255
            };
        }
    }
}
