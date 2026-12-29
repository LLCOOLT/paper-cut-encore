// The Spin Dash. Mario stays in the game's own standing, walking or running state, so walls, slopes, ledges and doors work
// as ever. While the dash lasts it only gives him his speed and direction (pce_SpinDashMove), holds his pose and turns his
// model. When another state, a scene or a menu takes over, that function isn't called in the frame, and pce_SpinDashFrame
// ends the dash.
#include <math.h>
#include <string.h>

#include <algorithm>

#include "encore/spin_dash.h"
#include "hid/manager.h"
#include "math/vector.h"
#include "paper_cut/linked_members.h"
#include "paper_cut/linked_spin.h"
#include "port/achievements.h"
#include "port/bindings.h"
#include "port/pm64_sfx.h"
#include "pouch/pouch.h"
#include "wld/chr/chr.h"
#include "wld/chr/style_mode.h"
#include "wld/fld/player/player.h"

namespace {

using wld::fld::player::Player;

// Times in frames of 1/60 second, speeds as parts of the run's.
struct Shape {
    f32 frames, fullSpeedFrames, fullSpeed;
    f32 slowing;  // in each frame after that
};
const Shape PLAIN = {48.0f, 32.0f, 2.0f, 0.25f};
const Shape SPEEDY = {58.0f, 42.0f, 2.7f, 0.45f};  // with Paper Mario 64's Speedy Spin on
const f32 LAST_SPEED = 0.1f;
const f32 WALL_FRAMES = 20.0f;  // held up for so long, he stops
const f32 REST_FRAMES = 12.0f;  // before the next one

/** How the dash looks. Angles in degrees for each frame. */
struct Look {
    const char* pose;  // the name the motion knows it by
    f32 firstTurn, turnGain, turnMax, turnLoss, turnMin;
    f32 dustFrames;
    const char* dust;
};
const Look kLooks[] = {
    // The pose and the turning of the GameCube version's spin that no button starts.
    {"M_P_2", 0.0f, 5.0f, 60.0f, 6.0f, 12.0f, 4.0f, "Eff_MAR_FLD_Walk_Plain"},
    {"ジャンプ", 20.0f, 0.0f, 20.0f, 0.0f, 20.0f, 3.0f, "Eff_MAR_FLD_Landing_Plain"},
};

struct Dash {
    const Player* player;  // null: none
    const Look* look;
    const Shape* shape;
    bool isMoving;  // it had its turn in this frame
    bool hasDirection;
    f32 direction;
    f32 time, wallTime, dustTime;
    f32 speed;  // a part of the run's
    f32 angle, turn;
    f32 side;  // which way round, 1 or -1
    f32 lastX, lastZ, lastStep;
};
Dash s_Dash;
f32 s_Rest = 0.0f;

/** The on-screen button was pressed in this frame. */
bool s_IsAsked = false;
/** The key or button that Paper Cut's bindings have for it, held by player 1 in the last frame. */
bool s_WasHeld = false;
int Ask(int isDown, int isRepeated) {
    if (isDown == 0 || isRepeated != 0 || linked::GetSetting("pm64_spin", 0, 0, 1) == 0) {
        return 0;
    }
    s_IsAsked = true;
    return 1;
}
/** The state he is in, when it is one that a dash can go on in: STATE_STAY, STATE_WALK or STATE_RUN; else -1. */
s32 GetGroundState(const Player& player) {
    const auto* state = player.m_StateManager->m_Current;
    const s32 id = state != nullptr ? state->m_Id : -1;
    return id == wld::fld::player::STATE_STAY || id == wld::fld::player::STATE_WALK || id == wld::fld::player::STATE_RUN ? id : -1;
}

void HoldPose(Player& player) {
    if (player.m_ModelLoads.m_AnimeNames[0] != s_Dash.look->pose) {
        player.changeAnime(s_Dash.look->pose, 0, 0.0f, false, false);
    }
}

const char SOUND[] = "SE_MAR_KururinJump";  // (the Tornado Jump's would suit too, but is only loaded for battles)

bool CanStart(Player& player) {
    return linked::GetSetting("pm64_spin", 0, 0, 1) != 0 && s_Rest <= 0.0f && (s_IsAsked || (!s_WasHeld && portBindingsHeldOn(PORT_BIND_SPIN_DASH, 0) != 0)) &&
           pouch::g_PouchData->side == pouch::SIDE_MARIO && strcmp(player.m_Style->m_Name, "NormalMario") == 0 &&
           player.isOnGround() && player.isFree() && player.canAct() && !player.m_UsePushAnime &&
           !pouch::g_PouchData->isSlowGo();
}

void Start(Player& player, bool hasDirection) {
    s_Dash = Dash();
    s_Dash.player = &player;
    s_Dash.look = &kLooks[linked::GetSetting("pm64_spin_look", 0, 0, 1) != 0 || portPm64SfxActive() != 0 ? 1 : 0];  // (that game's sound, that game's spin)
    s_Dash.shape = linked::HasSpeedySpin() ? &SPEEDY : &PLAIN;
    s_Dash.hasDirection = hasDirection;
    s_Dash.direction = hasDirection ? player.m_SystemCtrl->stickAngle : player.m_Dir;
    s_Dash.speed = hasDirection ? s_Dash.shape->fullSpeed : 0.0f;
    s_Dash.turn = s_Dash.look->firstTurn;
    s_Dash.side = player.m_Direction.isLeft() ? 1.0f : -1.0f;
    s_Dash.dustTime = s_Dash.look->dustFrames;
    player.m_UsePushAnime = true;  // walking and running leave the animation alone
    player.playSE(SOUND, 1.0f, 0.0f);
    portAchievementCounterAdd("spin_dashes", 1);
}

void End(Player& player) {
    player.m_2ndRot = math::Vec3(0.0f, 0.0f, 0.0f);
    player.m_MoveSpeed = std::min(player.m_MoveSpeed, player.getRunSpeed());
    player.m_UsePushAnime = false;
    const s32 state = GetGroundState(player);
    if (state >= 0 && player.m_ModelLoads.m_AnimeNames[0] == s_Dash.look->pose) {
        player.changeAnime(state == wld::fld::player::STATE_STAY   ? "静止"
                           : state == wld::fld::player::STATE_WALK ? "歩き"
                                                                   : "走り",
                           0, 0.0f, false, false);
    }
    s_Dash = Dash();
    s_Rest = REST_FRAMES;
}

/** Turns him by one step. True: his time is up, and he shows his side again. */
bool Turn(Player& player, f32 frames, bool isOver) {
    Dash& dash = s_Dash;
    const Look& look = *dash.look;
    dash.turn = isOver ? std::max(dash.turn - look.turnLoss * frames, look.turnMin)
                       : std::min(dash.turn + look.turnGain * frames, look.turnMax);
    const f32 rounds = floorf(dash.angle / 360.0f);
    dash.angle += dash.turn * frames;
    if (isOver && floorf(dash.angle / 360.0f) > rounds) {
        return true;
    }
    player.m_2ndRot = math::Vec3(0.0f, dash.side * fmodf(dash.angle, 360.0f), 0.0f);
    return false;
}

}  // namespace

bool pce_SpinDashMove(Player& player, s32 stickLevel) {
    Dash& dash = s_Dash;
    if (GetGroundState(player) < 0) {
        return false;
    }
    if (dash.player != &player) {
        dash.player = nullptr;
        if (!CanStart(player)) {
            return false;
        }
        Start(player, stickLevel != 0);
    } else if (!player.isFree()) {
        End(player);
        return false;
    }
    const f32 frames = player.m_Owner->m_Clock->m_Frames;
    const f32 x = player.m_Position.get_x(), z = player.m_Position.get_z();
    if (dash.lastStep > 0.0f) {
        const f32 went = hypotf(x - dash.lastX, z - dash.lastZ);
        dash.wallTime = went < 0.25f * dash.lastStep ? dash.wallTime + frames : 0.0f;
    }
    dash.time += frames;
    const bool isOver = dash.time >= dash.shape->frames || dash.wallTime >= WALL_FRAMES;
    if (Turn(player, frames, isOver)) {
        End(player);
        return false;
    }
    HoldPose(player);
    if (dash.hasDirection) {
        if (dash.time > dash.shape->fullSpeedFrames || isOver) {
            dash.speed = std::max(dash.speed - dash.shape->slowing * frames, LAST_SPEED);
        }
        player.m_Dir = dash.direction;
        dash.dustTime -= frames;
        if (dash.dustTime <= 0.0f && dash.speed > 1.0f) {
            dash.dustTime += dash.look->dustFrames;
            player.entryEffectAtPos(dash.look->dust, math::Vec3(0.0f, 0.0f, 0.0f));
        }
    }
    player.m_MoveSpeed = dash.speed * player.getRunSpeed();
    dash.isMoving = true;
    dash.lastX = x;
    dash.lastZ = z;
    dash.lastStep = player.m_MoveSpeed * frames * 0.5f;
    return true;
}

void pce_SpinDashFrame(Player& player) {
    if (s_Rest > 0.0f) {
        s_Rest -= player.m_Owner->m_Clock->m_Frames;
    }
    if (s_Dash.player == &player && !s_Dash.isMoving) {
        End(player);
    }
    s_Dash.isMoving = false;
    s_IsAsked = false;
    s_WasHeld = portBindingsHeldOn(PORT_BIND_SPIN_DASH, 0) != 0;
}

// The on-screen button (extern/paper_cut/settings/touch_overlay.cpp): a press asks as the binding does.
extern "C" {
int portSpinDashOn(void) { return linked::GetSetting("pm64_spin", 0, 0, 1) != 0 ? 1 : 0; }
void portSpinDashTouchHeld(int port) {
    if (port >= 0) {
        Ask(1, 0);
    }
}
}
