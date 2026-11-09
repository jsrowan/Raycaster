#include <cmath>
#include <algorithm>

#include "Game.h"

void Game::Update(const StepTimer& timer)
{
}

void Game::Render(const StepTimer& timer, Framebuffer& fb)
{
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
