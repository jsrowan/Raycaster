#pragma once

#include "StepTimer.h"
#include "Common.h"

class Game
{
public:
	Game() = default;

	void Update(const StepTimer& timer);
	void Render(const StepTimer& timer, Framebuffer& fb);
};
