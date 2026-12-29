// Luigi's higher jump. While he is the pick, his jump in the field
//   - rises by RISE more in the same time,
//   - slows down more gently near the top (below TOP_SPEED only TOP_PULL of the pull counts),
//   - begins to fall with FALL_START of the pull, so that he hangs for a moment.
// All other jumps stay: the paper forms', Yoshi's, those of jump stands and scenes, those on the Moon, and battles'.
#include <string.h>

#include <string>

#include "encore/features.h"
#include "encore/high_jump.h"
#include "math/vector.h"
#include "mode_kit/kit.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "wld/chr/chr.h"

namespace {

const f32 RISE = 1.06f;
const f32 TOP_SPEED = 0.2f;
const f32 TOP_PULL = 0.6f;
const f32 FALL_START = 0.5f;

/** The jump that is Luigi's, from its start to its top. */
bool s_IsHigh = false;
f32 s_LastStep = 0.0f;  // of its count of frames

/**
 * Places where the higher jump would reach what is not meant to be reached yet, or lead into a pit without a way out. There
 * he jumps like Mario. As they were found in the GameCube version (modes::FromRoom).
 */
struct Place {
    const char* map;
    f32 x0, z0, x1, z1, y0, y1;
};
const Place kPlainJump[] = {
    {"gor_02", -481, -71, -317, 38, -5, 5},     {"gor_02", -124, -364, -16, -138, 67, 78},
    {"gor_02", 206, -338, 401, 146, 128, 139},  {"jin_00", -695, 39, -495, 214, 146, 157},
    {"muj_03", -132, -107, 57, 107, 114, 125},  {"dou_03", -11, -397, 238, -193, 260, 270},
    {"las_00", -414, 132, -205, 344, 238, 249},
};

bool IsPlainJumpPlace(const math::Vec3& position) {
    const std::string& map = pouch::g_PouchData->mapName;
    const math::Vec3 place = pce::modes::FromRoom(map, position);
    const f32 x = place.get_x(), y = place.get_y(), z = place.get_z();
    for (const Place& one : kPlainJump) {
        if (map == one.map && x >= one.x0 && x <= one.x1 && y >= one.y0 && y <= one.y1 && z >= one.z0 && z <= one.z1) {
            return true;
        }
    }
    return false;
}

}  // namespace

void pce_StartHighJump(wld::chr::Jump& jump, const math::Vec3& position, bool isGiven) {
    // The Moon changes the scale of the pull.
    s_IsHigh = !isGiven && portPlayAs() == PORT_PLAY_AS_LUIGI && pce_GetOption("play_as.high_jump") != 0 && jump.data != nullptr &&
               strcmp(jump.data->name, "mario") == 0 && jump.scale == 1.0f && !IsPlainJumpPlace(position);
    s_LastStep = 0.0f;
    if (s_IsHigh) {
        for (f32& value : jump.params) {
            value *= RISE;
        }
    }
}

void pce_StepHighJump(wld::chr::Jump& jump, f32 lastSpeed, bool wasFalling) {
    if (!s_IsHigh) {
        return;
    }
    if (jump.falling) {
        if (!wasFalling) {
            jump.accelBase() *= FALL_START;
        }
        s_IsHigh = false;
        return;
    }
    if (jump.step < s_LastStep) {
        s_IsHigh = false;  // another jump: something cut his short
        return;
    }
    s_LastStep = jump.step;
    if (jump.speed() > 0.0f && jump.speed() < TOP_SPEED) {
        jump.speed() = lastSpeed + (jump.speed() - lastSpeed) * TOP_PULL;
    }
}
