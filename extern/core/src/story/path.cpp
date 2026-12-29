#include "path.h"

#include <math.h>

#include <algorithm>
#include <queue>
#include <unordered_map>

namespace pcc {
namespace story {
namespace {

const float CELL = 15.0f;
const float RADIUS = 14.0f;     // half of the player's width
const float STEP = 12.0f;       // the rise that is walked up between two cells
const float JUMP = 45.0f;       // the rise that a jump gets onto
const float DROP = 120.0f;      // the fall that is worth taking
const size_t MOST_NODES = 30000;

struct Node {
    int x, z;
    float y;
    int parent;
    float cost;
    bool jumps, isDone;
};

/** Two floors of one cell are different nodes when they are further apart than a step. */
long long Key(int x, int z, float y) {
    const long long level = static_cast<long long>(floorf(y / (STEP * 2.0f))) & 0xffff;
    return (static_cast<long long>(x & 0xffffff) << 40) | (static_cast<long long>(z & 0xffffff) << 16) | level;
}

/** Whether the player's body fits through from `a` to `b`; `lift`: how far over the ground it passes. */
bool Fits(World* world, const Vec3& a, const Vec3& b, float lift) {
    const float dx = b.x - a.x, dz = b.z - a.z, length = sqrtf(dx * dx + dz * dz);
    if (length < 0.01f) {
        return true;
    }
    const float nx = dx / length, nz = dz / length;
    const float base = std::max(a.y, b.y) + lift;
    for (const float height : {STEP + 3.0f, 32.0f}) {
        for (const float side : {-RADIUS, 0.0f, RADIUS}) {
            const Vec3 from = {a.x - nz * side, base + height, a.z + nx * side};
            const Vec3 to = {b.x - nz * side + nx * RADIUS, base + height, b.z + nx * side + nz * RADIUS};
            if (!world->IsClear(from, to)) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

std::vector<PathPoint> FindPath(World* world, const Vec3& from, const Vec3& to, const Blocked& blocked, bool* reaches) {
    *reaches = false;
    float ground = 0.0f;
    if (!world->GetFloor({from.x, from.y + STEP, from.z}, DROP, &ground)) {
        return {};
    }
    const auto place = [&](const Node& node) {
        Vec3 at;
        at.x = from.x + static_cast<float>(node.x) * CELL;
        at.y = node.y;
        at.z = from.z + static_cast<float>(node.z) * CELL;
        return at;
    };
    const auto distance = [&](const Vec3& at) { return hypotf(at.x - to.x, at.z - to.z) + fabsf(at.y - to.y) * 0.5f; };
    std::vector<Node> nodes = {{0, 0, ground, -1, 0.0f, false, false}};
    std::unordered_map<long long, int> known = {{Key(0, 0, ground), 0}};
    std::priority_queue<std::pair<float, int>> open;
    open.push({0.0f, 0});
    int best = 0;
    float bestDistance = distance(place(nodes[0]));
    while (!open.empty() && nodes.size() < MOST_NODES) {
        const int current = open.top().second;
        open.pop();
        if (nodes[current].isDone) {
            continue;
        }
        nodes[current].isDone = true;
        const Vec3 at = place(nodes[current]);
        if (distance(at) < bestDistance) {
            bestDistance = distance(at);
            best = current;
        }
        if (hypotf(at.x - to.x, at.z - to.z) <= CELL && fabsf(at.y - to.y) < 60.0f) {
            *reaches = true;
            best = current;
            break;
        }
        for (int dx = -1; dx <= 1; dx++) {
            for (int dz = -1; dz <= 1; dz++) {
                if (dx == 0 && dz == 0) {
                    continue;
                }
                Node next = {nodes[current].x + dx, nodes[current].z + dz, 0.0f, current, 0.0f, false, false};
                Vec3 there = place(next);
                there.y = at.y + JUMP;
                if (!world->GetFloor(there, JUMP + DROP, &next.y)) {
                    continue;
                }
                there.y = next.y;
                const float rise = next.y - at.y;
                next.jumps = rise > STEP;
                if (next.jumps && dx != 0 && dz != 0) {
                    continue;
                }
                float cost = CELL * (dx != 0 && dz != 0 ? 1.414f : 1.0f);
                cost += next.jumps ? 60.0f : rise < -STEP ? -rise : 0.0f;
                for (const auto& spot : blocked) {
                    if (hypotf(there.x - spot.first, there.z - spot.second) < CELL * 1.5f) {
                        cost += 400.0f;
                    }
                }
                next.cost = nodes[current].cost + cost;
                const auto old = known.find(Key(next.x, next.z, next.y));
                if (old != known.end() && (nodes[old->second].isDone || nodes[old->second].cost <= next.cost)) {
                    continue;
                }
                if (!Fits(world, at, there, 0.0f)) {
                    continue;
                }
                const int index = old != known.end() ? old->second : static_cast<int>(nodes.size());
                if (old != known.end()) {
                    nodes[index] = next;
                } else {
                    nodes.push_back(next);
                    known[Key(next.x, next.z, next.y)] = index;
                }
                open.push({-(next.cost + distance(there)), index});
            }
        }
    }
    std::vector<PathPoint> path;
    for (int i = best; i > 0; i = nodes[i].parent) {
        path.push_back({place(nodes[i]), nodes[i].jumps});
    }
    std::reverse(path.begin(), path.end());
    // Straight parts become one leg.
    std::vector<PathPoint> legs;
    Vec3 start = from;
    for (size_t i = 0; i < path.size(); i++) {
        const bool isLast = i + 1 == path.size();
        const bool turns = isLast || path[i].jumps || path[i + 1].jumps || fabsf(path[i + 1].at.y - path[i].at.y) > STEP ||
                           fabsf((path[i].at.x - start.x) * (path[i + 1].at.z - start.z) -
                                 (path[i].at.z - start.z) * (path[i + 1].at.x - start.x)) > 1.0f;
        if (turns) {
            legs.push_back(path[i]);
            start = path[i].at;
        }
    }
    return legs;
}

}  // namespace story
}  // namespace pcc
