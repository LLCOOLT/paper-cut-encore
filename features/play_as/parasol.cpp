// Peach's parasol. With Peach as the pick, A held as she comes down from a jump of her own opens it: she sinks slowly, for
// FLOAT_FRAMES at most, and drifts no faster than she walks. A let go closes it, and she falls as Mario does.
//
// The Spring Jump goes first, so that the same buttons do for her what they do for Mario: a jump in place with A held never
// opens it, and neither does one in which the stick has been turned a third of a round with A held.
//
// Times are counts of 1/60 second, as the game's jumps have them; lengths are this game's, a tenth of the GameCube version's.
#include <math.h>
#include <string.h>

#include <algorithm>

#include "../framework/kit.h"
#include "../framework/ready.h"
#include "../mode_kit/kit.h"
#include "encore/features.h"
#include "encore/hero_moves.h"
#include "hero_moves.h"
#include "hid/manager.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "wld/chr/pera_model.h"
#include "wld/fld/player/player.h"

namespace {

using namespace wld::fld::player;

const f32 FLOAT_FRAMES = 105.0f;
const f32 SINK = 0.1f;    // a count
const f32 BRAKE = 0.25f;  // opened in a faster fall: the share of the way to SINK in a count
const f32 DRIFT = 0.75f;  // of her walking speed

const f32 SPIN_TURN = 120.0f;                    // degrees one way
const f32 SPIN_STICK = 30.0f / 70.0f;
const f32 SPIN_JOLT = 90.0f;
const f32 SPIN_IDLE_FRAMES = 10.0f;

/**
 * Take-offs from which the float would reach what Mario's jump can't and what matters: a pit without a way out, a key too
 * early, a way round left out. There she opens it as anywhere, but comes down no farther than he would. The numbers are the
 * GameCube version's.
 */
struct Place {
    const char* map;
    f32 x0, z0, x1, z1, y0, y1;
};
const Place kMarioReach[] = {
    {"aji_13", -143.0f, -127.0f, 227.0f, 318.0f, 195.0f, 215.0f}, {"dou_03", -45.0f, -423.0f, 264.0f, -167.0f, 260.0f, 280.0f},
    {"dou_04", -38.0f, 22.0f, 128.0f, 188.0f, 7.0f, 18.0f},       {"gor_02", 195.0f, -347.0f, 409.0f, 155.0f, 128.0f, 139.0f},
    {"gor_03", 376.0f, -177.0f, 691.0f, 137.0f, 192.0f, 209.0f},  {"gor_03", 410.0f, -143.0f, 650.0f, 93.0f, 148.0f, 159.0f},
    {"jin_00", -786.0f, -2.0f, -388.0f, 443.0f, 195.0f, 205.0f},  {"jin_00", -799.0f, 17.0f, -388.0f, 400.0f, 143.0f, 160.0f},
    {"las_00", -425.0f, 105.0f, -180.0f, 355.0f, 238.0f, 249.0f}, {"las_24", -406.0f, -210.0f, 8.0f, 206.0f, 94.0f, 105.0f},
    {"mri_00", 13.0f, -345.0f, 363.0f, 5.0f, 156.0f, 167.0f},     {"mri_00", 4.0f, -354.0f, 314.0f, -44.0f, 137.0f, 148.0f},
    {"mri_16", -93.0f, -252.0f, 114.0f, -23.0f, 75.0f, 85.0f},    {"muj_03", -144.0f, -114.0f, 64.0f, 114.0f, 114.0f, 125.0f},
    {"muj_10", -30.0f, -170.0f, 198.0f, 57.0f, 12.0f, 30.0f},     {"tik_07", 222.0f, -547.0f, 412.0f, -352.0f, 95.0f, 105.0f},
    {"tou_10", -561.0f, -152.0f, -353.0f, 104.0f, 85.0f, 95.0f},  {"yuu_02", -212.0f, -212.0f, 212.0f, 202.0f, 195.0f, 205.0f},
};

bool IsMarioReach(const math::Vec3& position) {
    const std::string map = pouch::g_PouchData->mapName.c_str();
    const math::Vec3 place = pce::modes::FromRoom(map, position);
    const f32 x = place.get_x(), y = place.get_y(), z = place.get_z();
    for (const Place& box : kMarioReach) {
        if (map == box.map && x >= box.x0 && x <= box.x1 && y >= box.y0 && y <= box.y1 && z >= box.z0 && z <= box.z1) {
            return true;
        }
    }
    return false;
}

/** Her jump, from its take-off to the ground. */
struct Leap {
    bool isHers = false;
    bool isInPlace = false;   // no move at the take-off, nor since
    bool isReachMarios = false;
    f32 fallTime = 0.0f;      // since its top
    bool isOpen = false;
    bool wasOpen = false;     // at the last step to the side
    bool hasFloated = false;
    f32 step = 0.0f;          // the way to the side in a count as the parasol opened
    f32 top = 0.0f;           // the greatest height
    f32 sink = 0.0f;          // the last fall in a count
    f32 drop = 0.0f;          // how far below the top it ended
    // The stick's turning.
    f32 angle = 0.0f;
    bool hasAngle = false;
    f32 turned = 0.0f;
    f32 idle = 0.0f;
    bool hasSpun = false;
};
Leap s_Leap;

bool HasSpringJump() { return pouch::g_PouchData->getBootsLv() == 3; }

void ReadSpin(const Player& player, f32 counts) {
    const f32 x = player.m_Key.keys.stickX, y = player.m_Key.keys.stickY;
    const f32 length = sqrtf(x * x + y * y);
    if (length > 0.0f) {
        s_Leap.isInPlace = false;
    }
    if ((hid::g_Manager->m_PadHold & hid::PAD_A) == 0 || !HasSpringJump()) {
        s_Leap.turned = 0.0f;
        return;
    }
    if (length < SPIN_STICK) {
        s_Leap.idle += counts;
        if (s_Leap.idle > SPIN_IDLE_FRAMES) {
            s_Leap.turned = 0.0f;
            s_Leap.hasAngle = false;
        }
        return;
    }
    s_Leap.idle = 0.0f;
    const f32 angle = atan2f(y, x) * 57.29578f;
    if (s_Leap.hasAngle) {
        const f32 turn = remainderf(angle - s_Leap.angle, 360.0f);
        if (fabsf(turn) >= SPIN_JOLT || turn * s_Leap.turned < 0.0f) {
            s_Leap.turned = 0.0f;
        } else {
            s_Leap.turned += turn;
        }
        s_Leap.hasSpun |= fabsf(s_Leap.turned) >= SPIN_TURN;
    }
    s_Leap.angle = angle;
    s_Leap.hasAngle = true;
}

bool CanFloat(Player& player) {
    if (!s_Leap.isHers || !player.m_Jump.falling || s_Leap.fallTime > FLOAT_FRAMES || (hid::g_Manager->m_PadHold & hid::PAD_A) == 0 ||
        player.m_Pera->m_Type != 0 || !player.isFree()) {
        return false;
    }
    if (HasSpringJump() && pce_GetOption("spring_jump.standing_only") == 0 && (s_Leap.isInPlace || s_Leap.hasSpun)) {
        return false;
    }
    return true;
}

/** How many counts Mario takes from the top of the same jump until he is `drop` below it. */
f32 GetMarioTime(const wld::chr::JumpData* data, f32 drop) {
    f32 params[4];
    memcpy(params, data->fallParams, sizeof(params));
    const f32 most = -0.5f * data->hitObjParam;  // the limit is one for two counts
    f32 fallen = 0.0f;
    for (s32 count = 1; count < 240; count++) {
        if ((count & 1) != 0) {
            params[2] += params[3];
            params[1] += params[2];
            params[0] += params[1];
        }
        const f32 fall = std::min(-params[0], most);
        if (fall > 0.0f && fallen + fall >= drop) {
            return static_cast<f32>(count - 1) + std::max(0.0f, drop - fallen) / fall;
        }
        fallen += fall;
    }
    return 240.0f;
}

/**
 * `step` in a count, or as much less as it takes to be no farther than Mario is at this height: he moves only for the time
 * that he takes for the same bit of the way down. At the top, where neither falls, she moves as he does.
 */
f32 LevelWithMario(const Player& player, f32 step, f32 counts) {
    if (s_Leap.sink <= 0.0f || counts <= 0.0f) {
        return step;
    }
    const wld::chr::JumpData* data = player.m_Jump.data;
    const f32 time = GetMarioTime(data, s_Leap.drop) - GetMarioTime(data, s_Leap.drop - s_Leap.sink * counts);
    return time < counts ? step * time / counts : step;
}

bool IsInJump(const Player& player) {
    const PlayerState* state = static_cast<const PlayerState*>(player.m_StateManager->m_Current);
    return state != nullptr && (state->m_Id == STATE_JUMP || state->m_Id == STATE_AIR_UP || state->m_Id == STATE_AIR_DOWN);
}

void Watch() {
    Player* player = pce::features::GetPlayer();
    if (s_Leap.isHers && (player == nullptr || portPlayAs() != PORT_PLAY_AS_PEACH || !IsInJump(*player))) {
        s_Leap = Leap();
    }
}
pce::features::EachFrame s_Watch(Watch);

}  // namespace

void pce_JumpBegins(Player* player, bool isGiven) {
    s_Leap = Leap();
    if (isGiven || portPlayAs() != PORT_PLAY_AS_PEACH || !pce::features::IsReady("play_as") || player != pce::features::GetPlayer() ||
        player->m_Jump.data == nullptr || strcmp(player->m_Jump.data->name, "mario") != 0 || player->isYoshiRide() ||
        pouch::g_PouchData->side != pouch::SIDE_MARIO) {
        return;
    }
    s_Leap.isHers = true;
    s_Leap.isInPlace = player->m_MoveSpeed == 0.0f;
    s_Leap.isReachMarios = IsMarioReach(player->m_Position);
    s_Leap.top = player->m_Position.get_y();
}

f32 pce_FloatDown(Player* player, f32 from, f32 to, f32 lastSpeed) {
    if (!s_Leap.isHers || player != pce::features::GetPlayer() || !IsInJump(*player)) {
        return to;
    }
    const f32 counts = player->m_Owner->m_Clock->m_Frames;
    if (counts <= 0.0f) {
        return to;
    }
    ReadSpin(*player, counts);
    wld::chr::Jump& jump = player->m_Jump;
    s_Leap.top = std::max(s_Leap.top, from);
    s_Leap.fallTime = jump.falling ? s_Leap.fallTime + counts : 0.0f;
    s_Leap.isOpen = CanFloat(*player);
    if (s_Leap.isOpen) {
        f32 speed = std::min(lastSpeed, 0.0f);
        if (speed < -SINK) {
            to = from;
            for (s32 i = 0; i < static_cast<s32>(counts); i++) {
                speed += (-SINK - speed) * BRAKE;
                to += speed;
            }
        } else {
            // At the top of the jump she falls as slowly as Mario does, or a ledge that he just clears would stop her.
            speed = std::clamp((to - from) / counts, -SINK, 0.0f);
            to = from + speed * counts;
        }
        // The fall's curve begins anew at this speed, so that she falls as from the top once the parasol closes.
        memcpy(jump.params, jump.data->fallParams, sizeof(jump.params));
        jump.step = 0.0f;
        jump.speed() = speed;
    }
    s_Leap.sink = std::max(0.0f, (from - to) / counts);
    s_Leap.drop = s_Leap.top - to;
    return to;
}

void pce_LimitDrift(Player* player, f32* stepX, f32* stepZ) {
    if (!s_Leap.isHers || player != pce::features::GetPlayer()) {
        return;
    }
    const f32 counts = player->m_Owner->m_Clock->m_Frames;
    const f32 step = counts > 0.0f ? sqrtf(*stepX * *stepX + *stepZ * *stepZ) / counts : 0.0f;
    f32 most = step;
    if (s_Leap.isOpen) {
        if (!s_Leap.wasOpen) {
            s_Leap.hasFloated = true;
            s_Leap.step = step;
        }
        // Never so little that she comes down before the place that his jump reaches.
        const f32 level = LevelWithMario(*player, s_Leap.step, counts);
        most = s_Leap.isReachMarios ? level : std::max(level, 0.5f * player->getWalkSpeed() * DRIFT);
    } else if (s_Leap.hasFloated && s_Leap.isReachMarios && s_Leap.sink > 0.0f) {
        most = LevelWithMario(*player, step, counts);
    }
    s_Leap.wasOpen = s_Leap.isOpen;
    if (step > most && step > 0.0f) {
        *stepX *= most / step;
        *stepZ *= most / step;
    }
}

namespace pce {
namespace hero_moves {

Pose GetFloatPose() {
    Pose pose;
    if (s_Leap.isHers && s_Leap.isOpen) {
        pose.file = "PCH";
        pose.recipe = "M_J_1P";
    }
    return pose;
}

}  // namespace hero_moves
}  // namespace pce
