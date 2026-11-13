#pragma once

#include <DirectXMath.h>

#include "StepTimer.h"
#include "Common.h"

class Game
{
public:
	Game();

	void Update(const StepTimer& timer);
	void Render(const StepTimer& timer, Framebuffer& fb);

private:
	DirectX::XMFLOAT2 m_pos;    // Position of the player
	DirectX::XMFLOAT2 m_dir;    // Direction the player is facing (unit vector)
	DirectX::XMFLOAT2 m_plane;  // Camera plane, orthogonal to m_dir

	// This will hold all the textures used for the game
	std::vector<Color> m_textures;
};
