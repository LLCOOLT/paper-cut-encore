#pragma once
// Finds a way over the ground from what the engine says about its map's collision.

#include <utility>
#include <vector>

#include "pcc/story.h"

namespace pcc {
namespace story {

struct PathPoint {
    Vec3 at;
    bool jumps = false;  // reached from the point before by a jump
};

/** Places the player got stuck at: x, z. The search keeps away from them. */
typedef std::vector<std::pair<float, float>> Blocked;

/**
 * The way from `from` to `to`, without `from`. When `to` cannot be reached it ends at the reachable place nearest to
 * it. Empty: the engine has no collision to ask, or there is nowhere to go. `*reaches`: whether it gets there.
 */
std::vector<PathPoint> FindPath(World* world, const Vec3& from, const Vec3& to, const Blocked& blocked, bool* reaches);

}  // namespace story
}  // namespace pcc
