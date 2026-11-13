#include <cmath>
#include <algorithm>
#include <array>

#include <immintrin.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "Game.h"

namespace
{
    constexpr int MAP_WIDTH = 24;
    constexpr int MAP_HEIGHT = 24;
    constexpr int TEX_WIDTH = 64;
    constexpr int TEX_HEIGHT = 64;
    constexpr float FOV = 0.66f;
    constexpr float RADIUS = 0.2f;

    constexpr std::array<const char*, 8> g_texturePaths = {
        "Tex/Eagle.png",
        "Tex/Redbrick.png",
        "Tex/Purplestone.png",
        "Tex/Greystone.png",
        "Tex/Bluestone.png",
        "Tex/Mossy.png",
        "Tex/Wood.png",
        "Tex/Colorstone.png"
    };

    // 0: empty space
    // other values > 0 indicate wall textures
    int g_map[MAP_HEIGHT][MAP_WIDTH] = {
        {4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,7,7,7,7,7,7,7,7},
        {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,7,0,0,0,0,0,0,7},
        {4,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,7},
        {4,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,7},
        {4,0,3,0,0,0,0,0,0,0,0,0,0,0,0,0,7,0,0,0,0,0,0,7},
        {4,0,4,0,0,0,0,5,5,5,5,5,5,5,5,5,7,7,0,7,7,7,7,7},
        {4,0,5,0,0,0,0,5,0,5,0,5,0,5,0,5,7,0,0,0,7,7,7,1},
        {4,0,6,0,0,0,0,5,0,0,0,0,0,0,0,5,7,0,0,0,0,0,0,8},
        {4,0,7,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,7,7,7,1},
        {4,0,8,0,0,0,0,5,0,0,0,0,0,0,0,5,7,0,0,0,0,0,0,8},
        {4,0,0,0,0,0,0,5,0,0,0,0,0,0,0,5,7,0,0,0,7,7,7,1},
        {4,0,0,0,0,0,0,5,5,5,5,0,5,5,5,5,7,7,7,7,7,7,7,1},
        {6,6,6,6,6,6,6,6,6,6,6,0,6,6,6,6,6,6,6,6,6,6,6,6},
        {8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,4},
        {6,6,6,6,6,6,0,6,6,6,6,0,6,6,6,6,6,6,6,6,6,6,6,6},
        {4,4,4,4,4,4,0,4,4,4,6,0,6,2,2,2,2,2,2,2,3,3,3,3},
        {4,0,0,0,0,0,0,0,0,4,6,0,6,2,0,0,0,0,0,2,0,0,0,2},
        {4,0,0,0,0,0,0,0,0,0,0,0,6,2,0,0,5,0,0,2,0,0,0,2},
        {4,0,0,0,0,0,0,0,0,4,6,0,6,2,0,0,0,0,0,2,2,0,2,2},
        {4,0,6,0,6,0,0,0,0,4,6,0,0,0,0,0,5,0,0,0,0,0,0,2},
        {4,0,0,5,0,0,0,0,0,4,6,0,6,2,0,0,0,0,0,2,2,0,2,2},
        {4,0,6,0,6,0,0,0,0,4,6,0,6,2,0,0,5,0,0,2,0,0,0,2},
        {4,0,0,0,0,0,0,0,0,4,6,0,6,2,0,0,0,0,0,2,0,0,0,2},
        {4,4,4,4,4,4,4,4,4,4,1,1,1,2,2,2,2,2,2,3,3,3,3,3}
    };

    // Stores results of DDA for 16 rows
    struct alignas(32) WallChunkResults
    {
        float texY[16];
        float texYStep[16];
        int lineHeight[16];
        int texX[16];
        int drawStart[16];
        int drawEnd[16];
        int texId[16];
    };

    struct ChunkData8
    {
        __m256 texY;
        __m256 texYStep;
        __m256i lineHalfHeight;
        __m256i texX;
        __m256i drawStart;
        __m256i drawEnd;
        __m256i texId;
    };

    // Horizontal reduction
    __forceinline int ReduceMax256(__m256i vec)
    {
        __m128i lo = _mm256_castsi256_si128(vec);
        __m128i hi = _mm256_extracti128_si256(vec, 1);
        __m128i m = _mm_max_epi32(lo, hi);
        m = _mm_max_epi32(m, _mm_shuffle_epi32(m, _MM_SHUFFLE(1, 0, 3, 2)));
        m = _mm_max_epi32(m, _mm_shuffle_epi32(m, _MM_SHUFFLE(2, 3, 0, 1)));
        return _mm_cvtsi128_si32(m);
    }

    bool CheckMap(float x, float y)
    {
        return (g_map[static_cast<int>(y - RADIUS)][static_cast<int>(x - RADIUS)] == 0)
            && (g_map[static_cast<int>(y - RADIUS)][static_cast<int>(x + RADIUS)] == 0)
            && (g_map[static_cast<int>(y + RADIUS)][static_cast<int>(x - RADIUS)] == 0)
            && (g_map[static_cast<int>(y + RADIUS)][static_cast<int>(x + RADIUS)] == 0);
    }
}

Game::Game() :
    m_pos(11.5f, 22.0f), m_dir(0.0f, -1.0f), m_plane(FOV, 0.0f)
{
    // Allocate the memory for the textures and load them
    m_textures.resize(g_texturePaths.size() * TEX_HEIGHT * TEX_WIDTH);

    for (int i = 0; i < g_texturePaths.size(); ++i)
    {
        int x, y, n;
        unsigned char* pImg = stbi_load(g_texturePaths[i], &x, &y, &n, 4);
        if (!pImg)
        {
            throw std::runtime_error("Error: Failed to load texture");
        }

        Color* pDst = &m_textures[i * TEX_HEIGHT * TEX_WIDTH];
        memcpy(pDst, pImg, y * x * sizeof(Color));
    }
}

void Game::Update(const StepTimer& timer)
{
    float moveSpeed = static_cast<float>(4.0 * timer.GetFrameDeltaSeconds());
    float rotSpeed = static_cast<float>(2.0 * timer.GetFrameDeltaSeconds());
    
    // Move the camera forward and back
    if (GetAsyncKeyState('W') < 0)
    {
        float newX = std::clamp(m_pos.x + m_dir.x * moveSpeed, 0.0f, MAP_WIDTH - 1.0f);
        float newY = std::clamp(m_pos.y + m_dir.y * moveSpeed, 0.0f, MAP_HEIGHT - 1.0f);
        if (CheckMap(newX, m_pos.y))
        {
            m_pos.x = newX;
        }
        if (CheckMap(m_pos.x, newY))
        {
            m_pos.y = newY;
        }
    }
    if (GetAsyncKeyState('S') < 0)
    {
        float newX = std::clamp(m_pos.x - m_dir.x * moveSpeed, 0.0f, MAP_WIDTH - 1.0f);
        float newY = std::clamp(m_pos.y - m_dir.y * moveSpeed, 0.0f, MAP_HEIGHT - 1.0f);
        if (CheckMap(newX, m_pos.y))
        {
            m_pos.x = newX;
        }
        if (CheckMap(m_pos.x, newY))
        {
            m_pos.y = newY;
        }
    }

    // Move the camera direction left and right
    if (GetAsyncKeyState('D') < 0)
    {
        float oldDirX = m_dir.x;
        m_dir.x = m_dir.x * cos(-rotSpeed) - m_dir.y * sin(-rotSpeed);
        m_dir.y = oldDirX * sin(-rotSpeed) + m_dir.y * cos(-rotSpeed);
    }
    if (GetAsyncKeyState('A') < 0)
    {
        float oldDirX = m_dir.x;
        m_dir.x = m_dir.x * cos(rotSpeed) - m_dir.y * sin(rotSpeed);
        m_dir.y = oldDirX * sin(rotSpeed) + m_dir.y * cos(rotSpeed);
    }

    m_plane.x = FOV * m_dir.y;
    m_plane.y = -FOV * m_dir.x;
}

void Game::Render(const StepTimer& timer, Framebuffer& fb)
{
    fb.Clear();

    float w = static_cast<float>(fb.Width());
    float h = static_cast<float>(fb.Height());

    // Perform a ray-cast for each horizontal stripe
    for (int y = fb.Height() / 2; y < fb.Height(); y++)
    {
        float rayX0 = m_dir.x - m_plane.x;
        float rayY0 = m_dir.y - m_plane.y;
        float rayX1 = m_dir.x + m_plane.x;
        float rayY1 = m_dir.y + m_plane.y;

        // Current y position compared to the horizon and vertical position of the camera
        int p = y - fb.Height() / 2;
        // Horizontal distance from the camera to the floor for the current row
        float rowDistance = 0.5f * h / p;

        // Start vector in world coordinates at the leftmost column
        float startX = m_pos.x + rowDistance * rayX0;
        float startY = m_pos.y + rowDistance * rayY0;
        // Step vector in world coordinates when stepping parallel to the camera plane
        float stepX = rowDistance * (rayX1 - rayX0) / w;
        float stepY = rowDistance * (rayY1 - rayY0) / w;
        // Compute the 8 current working positions as vectors
        const __m256 offsets = _mm256_setr_ps(0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f);
        __m256 currX = _mm256_fmadd_ps(offsets, _mm256_set1_ps(stepX), _mm256_set1_ps(startX));
        __m256 currY = _mm256_fmadd_ps(offsets, _mm256_set1_ps(stepY), _mm256_set1_ps(startY));
        
        for (int x = 0; x < fb.Width(); x += 8)
        {
            // Cell coordinates are obtained by flooring the current positions
            const __m256 cellX = _mm256_floor_ps(currX);
            const __m256 cellY = _mm256_floor_ps(currY);

            // Texture coordinates are obtained using the fractional part
            const __m256 tx = _mm256_mul_ps(_mm256_sub_ps(currX, cellX), _mm256_set1_ps(TEX_WIDTH));
            const __m256 ty = _mm256_mul_ps(_mm256_sub_ps(currY, cellY), _mm256_set1_ps(TEX_HEIGHT));
            const __m256i txi = _mm256_and_si256(_mm256_cvttps_epi32(tx), _mm256_set1_epi32(TEX_WIDTH - 1));
            const __m256i tyi = _mm256_and_si256(_mm256_cvttps_epi32(ty), _mm256_set1_epi32(TEX_HEIGHT - 1));
            
            // Increment currX and currY by 8 times the step size
            currX = _mm256_add_ps(currX, _mm256_set1_ps(8.0f * stepX));
            currY = _mm256_add_ps(currY, _mm256_set1_ps(8.0f * stepY));

            // These indices will be used to gather the textures
            const __m256i indices = _mm256_add_epi32(txi,
                _mm256_mullo_epi32(tyi, _mm256_set1_epi32(TEX_WIDTH)));

            __m256i colors = _mm256_i32gather_epi32(
                reinterpret_cast<const int*>(&m_textures[3 * TEX_HEIGHT * TEX_WIDTH]), indices, 4);
            colors = _mm256_and_si256(_mm256_srli_epi32(colors, 1), _mm256_set1_epi32(0x7f7f7f));
            _mm256_store_si256(reinterpret_cast<__m256i*>(&fb(fb.Height() - y - 1, x)), colors);

            colors = _mm256_i32gather_epi32(reinterpret_cast<const int*>(
                &m_textures[6 * TEX_HEIGHT * TEX_WIDTH]), indices, 4);
            colors = _mm256_and_si256(_mm256_srli_epi32(colors, 1), _mm256_set1_epi32(0x7f7f7f));
            _mm256_store_si256(reinterpret_cast<__m256i*>(&fb(y, x)), colors);
        }
    }

    // Perform a ray-cast for each vertical stripe
    for (int x0 = 0; x0 < fb.Width(); x0 += 16)
    {
        // Storage for data
        ChunkData8 chunks[2];
        
        for (int i = 0; i < 2; ++i)
        {
            int x = x0 + 8 * i;
            auto& chunk = chunks[i];

            // Position on the camera plane in [-1, 1]
            const __m256 offsets = _mm256_add_ps(_mm256_set1_ps(static_cast<float>(x)),
                _mm256_setr_ps(0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f));
            const __m256 cameraX = _mm256_fmadd_ps(offsets, _mm256_set1_ps(2.0f / w),
                _mm256_set1_ps(-1.0f));
            const __m256 rayX = _mm256_fmadd_ps(cameraX, _mm256_set1_ps(m_plane.x), 
                _mm256_set1_ps(m_dir.x));
            const __m256 rayY = _mm256_fmadd_ps(cameraX, _mm256_set1_ps(m_plane.y),
                _mm256_set1_ps(m_dir.y));

            // Note: The algorithm still works here if rayX, rayY are zero
            const __m256 signMask = _mm256_set1_ps(-0.0f);
            const __m256 deltaX = _mm256_div_ps(_mm256_set1_ps(1.0f), _mm256_andnot_ps(signMask, rayX));
            const __m256 deltaY = _mm256_div_ps(_mm256_set1_ps(1.0f), _mm256_andnot_ps(signMask, rayY));

            int mapX = static_cast<int>(m_pos.x);
            int mapY = static_cast<int>(m_pos.y);

            // We need to compute vectors stepX and sideDistX, which depend on the sign of rayX.
            // If rayX < 0.0f then stepX = -1 and sideDistX = (m_pos.x - mapX) * deltaX.
            // If rayX >= 0.0f then stepX = 1 and sideDistX = (mapX + 1.0f - m_pos.x) * deltaX
            const __m256 rayMaskX = _mm256_cmp_ps(rayX, _mm256_setzero_ps(), _CMP_LT_OQ);
            const __m256i stepX = _mm256_blendv_epi8(_mm256_set1_epi32(1),
                _mm256_set1_epi32(-1), _mm256_castps_si256(rayMaskX));
            __m256 sideDistX = _mm256_mul_ps(deltaX,
                _mm256_blendv_ps(_mm256_set1_ps(mapX + 1.0f - m_pos.x), 
                _mm256_set1_ps(m_pos.x - mapX), rayMaskX));
            
            // Now do the same for stepY and sideDistY
            const __m256 rayMaskY = _mm256_cmp_ps(rayY, _mm256_setzero_ps(), _CMP_LT_OQ);
            const __m256i stepY = _mm256_blendv_epi8(_mm256_set1_epi32(1),
                _mm256_set1_epi32(-1), _mm256_castps_si256(rayMaskY));
            __m256 sideDistY = _mm256_mul_ps(deltaY,
                _mm256_blendv_ps(_mm256_set1_ps(mapY + 1.0f - m_pos.y),
                _mm256_set1_ps(m_pos.y - mapY), rayMaskY));

            // All rays will start from the same posiiton so we broadcast it out
            __m256i mapVecX = _mm256_set1_epi32(mapX);
            __m256i mapVecY = _mm256_set1_epi32(mapY);

            // After the loop we need to know which side was last hit as well as the hit index
            __m256i hit = _mm256_setzero_si256();
            __m256i side = _mm256_setzero_si256();

            // Start the main DDA loop, use an active mask
            __m256i activeMask = _mm256_set1_epi32(-1);
            while (!_mm256_testz_si256(activeMask, activeMask))
            {
                const __m256 stepXMask = _mm256_cmp_ps(sideDistX, sideDistY, _CMP_LT_OQ);
                const __m256 advanceX = _mm256_and_ps(stepXMask, _mm256_castsi256_ps(activeMask));
                const __m256 advanceY = _mm256_andnot_ps(stepXMask, _mm256_castsi256_ps(activeMask));

                sideDistX = _mm256_add_ps(sideDistX, _mm256_and_ps(advanceX, deltaX));
                sideDistY = _mm256_add_ps(sideDistY, _mm256_and_ps(advanceY, deltaY));
                mapVecX = _mm256_add_epi32(mapVecX, _mm256_and_si256(_mm256_castps_si256(advanceX), stepX));
                mapVecY = _mm256_add_epi32(mapVecY, _mm256_and_si256(_mm256_castps_si256(advanceY), stepY));

                // Gather map indices and see if they hit
                const __m256i indices = _mm256_add_epi32(mapVecX,
                    _mm256_mullo_epi32(mapVecY, _mm256_set1_epi32(MAP_WIDTH)));
                const __m256i mapValues = _mm256_mask_i32gather_epi32(_mm256_setzero_si256(), g_map[0],
                    indices, activeMask, 4);
                const __m256i hitMask = _mm256_cmpgt_epi32(mapValues, _mm256_setzero_si256());

                // Update the values which got a hit this round
                hit = _mm256_or_si256(hit, mapValues);
                // If we had a hit the where advanceX was true, the hit was on the X side
                side = _mm256_or_si256(side, _mm256_and_si256(_mm256_castps_si256(advanceX), hitMask));
                // Update the active mask too
                activeMask = _mm256_andnot_si256(hitMask, activeMask);
            }

            // Store the side mask in the top 16 bits, and the texture ID minus one in the bottom 16
            chunk.texId = _mm256_or_epi32(_mm256_sub_epi32(hit, _mm256_set1_epi32(1)),
                _mm256_slli_epi32(side, 16));
            
            // Compute perpendicular distance to the wall
            const __m256 sideMask = _mm256_castsi256_ps(side);
            const __m256 perpWallDist = _mm256_blendv_ps(_mm256_sub_ps(sideDistY, deltaY),
                _mm256_sub_ps(sideDistX, deltaX), sideMask);

            // Compute line height, start and end
            const __m256 lineHeightf = _mm256_div_ps(_mm256_set1_ps(h), perpWallDist);
            chunk.texYStep = _mm256_div_ps(_mm256_set1_ps(TEX_HEIGHT), _mm256_floor_ps(lineHeightf));
            
            // Get half the line height
            const __m256i lineHalfHeight = _mm256_srai_epi32(_mm256_cvttps_epi32(lineHeightf), 1);
            const __m256i midPoint = _mm256_set1_epi32(fb.Height() / 2);
            __m256i startPoint = _mm256_sub_epi32(midPoint, lineHalfHeight);
            startPoint = _mm256_max_epi32(startPoint, _mm256_setzero_si256());
            __m256i endPoint = _mm256_add_epi32(midPoint, lineHalfHeight);
            endPoint = _mm256_min_epi32(endPoint, _mm256_set1_epi32(fb.Height() - 1));

            // Store results
            chunk.lineHalfHeight = lineHalfHeight;
            chunk.drawStart = startPoint;
            chunk.drawEnd = endPoint;

            // Compute position of the wall
            __m256 wallX = _mm256_blendv_ps(_mm256_fmadd_ps(perpWallDist, rayX, _mm256_set1_ps(m_pos.x)),
                _mm256_fmadd_ps(perpWallDist, rayY, _mm256_set1_ps(m_pos.y)), sideMask);
            wallX = _mm256_sub_ps(wallX, _mm256_floor_ps(wallX));

            // Compute texture coordinate on the wall
            __m256i texX = _mm256_cvttps_epi32(_mm256_mul_ps(wallX, _mm256_set1_ps(TEX_WIDTH)));
            const __m256i texMask1 = _mm256_castps_si256(_mm256_or_ps(_mm256_andnot_ps(rayMaskX, sideMask), 
                _mm256_andnot_ps(sideMask, rayMaskY)));
            const __m256i texMask2 = _mm256_set1_epi32(TEX_WIDTH - 1);
            texX = _mm256_xor_si256(texX, _mm256_and_si256(texMask1, texMask2));
            texX = _mm256_and_si256(texX, texMask2);
            
            // Store results
            chunk.texX = texX;
        }

        // Find which column had the largest height
        __m256i maxHalfHeightVec = _mm256_max_epi32(chunks[0].lineHalfHeight, chunks[1].lineHalfHeight);
        int maxHalfHeight = ReduceMax256(maxHalfHeightVec);

        // Compute start and end points
        int minDrawStart = std::max(0, fb.Height() / 2 - maxHalfHeight);
        int maxDrawEnd = std::min(fb.Height() - 1, fb.Height() / 2 + maxHalfHeight);

        for (int i = 0; i < 2; i++)
        {
            auto& chunk = chunks[i];
            chunk.texY = _mm256_mul_ps(chunk.texYStep, _mm256_add_ps(
                _mm256_set1_ps(static_cast<float>(minDrawStart - fb.Height() / 2)), 
                _mm256_cvtepi32_ps(chunk.lineHalfHeight)));
        }

        // Write out all rows for the 16 columns
        for (int y = minDrawStart; y < maxDrawEnd; ++y)
        {
            for (int i = 0; i < 2; ++i)
            {
                int x = x0 + i * 8;
                auto& chunk = chunks[i];

                // Unpack -- low bits are the texture ID
                __m256i texId = _mm256_and_si256(chunk.texId, _mm256_set1_epi32(0xffff));

                // Mask for draw start and draw end
                const __m256i storeMask = _mm256_and_si256(
                    _mm256_cmpgt_epi32(_mm256_set1_epi32(y + 1), chunk.drawStart),
                    _mm256_cmpgt_epi32(chunk.drawEnd, _mm256_set1_epi32(y))); 

                // Texture Y coordinate needs to be converted to an integer first
                const __m256i texYi = _mm256_and_si256(_mm256_cvttps_epi32(chunk.texY), 
                    _mm256_set1_epi32(TEX_HEIGHT - 1));
                chunk.texY = _mm256_add_ps(chunk.texY, chunk.texYStep);

                // Find the gather indices. The offset into the current texture is
                // texYi * TEX_WIDTH + texX and texId gives the number of each texture.
                __m256i indices = _mm256_add_epi32(chunk.texX,
                    _mm256_mullo_epi32(texYi, _mm256_set1_epi32(TEX_WIDTH)));
                indices = _mm256_add_epi32(indices,
                    _mm256_mullo_epi32(texId, _mm256_set1_epi32(TEX_HEIGHT * TEX_WIDTH)));

                // Execute the gather
                __m256i colors = _mm256_i32gather_epi32(
                    reinterpret_cast<const int*>(&m_textures[0]), indices, 4);

                // Darken the color for sides facing away
                const __m256i dark = _mm256_and_si256(
                    _mm256_srli_epi32(colors, 1),
                    _mm256_set1_epi32(0x7f7f7f));
                const __m256i sideMask = _mm256_srai_epi32(chunk.texId, 16);
                colors = _mm256_blendv_epi8(dark, colors, sideMask);

                // Write into the framebuffer using a masked store
                _mm256_maskstore_epi32(reinterpret_cast<int*>(&fb(y, x)), storeMask, colors);
            }
        }
    }
}
