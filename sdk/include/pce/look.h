#pragma once
// A pass over the finished scene, before the game's 2D layers: Paper Cut's Remaster, the time of day's colours, the stars, and sunglasses on
// the characters. It reads the scene's depth, so that it knows what is far and what stands before what.

#include <vector>

namespace pce {
namespace gfx {

/** Sunglasses: a flat box in the world, given by its middle and the ways to its right and upper side. */
struct Glasses {
    float center[3];
    float right[3];
    float up[3];
};

/**
 * Paper Cut's Remaster (port/remaster.h) and its Soft shadows and bounce light. Lengths are the world's, widths on the
 * picture are for one of 480 lines. A part whose strength is 0 isn't drawn.
 */
struct Remaster {
    float corners, cornersReach;              // the shade where things meet
    float rim, rimWay[2], rimColor[3];        // the light on edges; its way on the picture, up and right
    float blur, sharpAt;                      // out of focus: the largest blur, and how far away it is sharp
    float grade, saturation, contrast;        // the area's colours
    float darkTint[3], lightTint[3];
    int softLight;                            // 0 off, 1 on, 2 with light that bounces off colours
    float toLamp[3];                          // the way to the main light, length 1

    bool IsEmpty() const { return corners <= 0.0f && rim <= 0.0f && blur <= 0.0f && grade <= 0.0f && softLight <= 0; }
};

struct Look {
    /** From the screen (x and y from -1 to 1, depth 0 to 1, 1) to the world, before the division by w; a row for each. */
    float inverse[4][4];
    float eye[3];
    float forward[3];  // where the camera looks, length 1
    int width, height;  // of the picture in the target, from its first texel
    float focus;        // how far the camera's target is

    // The time of day; `weight` 0: none.
    float weight;
    float light[3], shadow[3], lift[3], saturation;
    float glow[3], glowAmount;
    float sky[3], skyAmount;
    float haze, keep, stars;
    float nearShare;  // of what is near: 0 indoors, where only the sky in the windows changes
    bool isForest;    // the sky is seen between the trees, without a far layer of its own

    std::vector<Glasses> glasses;  // 64 at most are drawn

    float onto[4][4];  // from the world (x, y, z, 1) to the screen, before the division; only the remaster needs it
    Remaster remaster;
};

/**
 * Records the pass. `commandBuffer`: an nn::gfx::CommandBuffer that is recorded; `target`: the picture's
 * nn::gfx::ColorTargetView, 10 bits for each colour; `depth`: the scene's nn::gfx::DepthStencilView. The targets and all
 * other state stay as they are.
 */
void DrawLook(void* commandBuffer, const void* target, const void* depth, const Look& look);

}  // namespace gfx
}  // namespace pce
