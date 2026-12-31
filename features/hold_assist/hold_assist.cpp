// Buttons that stay held after a tap, and a stick that turns by itself. Both happen on the way from the controller to the
// game (hud/keys.h), so every move works by the game's own rules.
#include "hold_assist.h"

#include <math.h>
#include <stdlib.h>

#include "encore/lent_moves.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "paper_cut/comfort_setting.h"
#include "port/bindings.h"
#include "port/discover.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/sac/steps.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

static const pce::paper_cut::Setting s_TapSetting("hold_toggle");
static const pce::paper_cut::Setting s_SpinSetting("spin_hold");
static const pce::paper_cut::Setting s_MashSetting("hold_to_mash");

namespace wld {
namespace btl {
namespace ac {
s32 PowerGaugeMain();
s32 PowerGaugeLv2Main();
s32 RepeatDlyMain();
s32 RepeatDlyLvMain();
}  // namespace ac
}  // namespace btl
}  // namespace wld

using namespace pce::input;
using wld::fld::player::Player;

namespace {

/** The state of Mario on the field, -1 when there is none. */
s32 GetPlayerState() {
    if (!pce::hud::IsInGame() || wld::fld::g_Manager->isBattle() || wld::fld::player::g_Manager == nullptr) {
        return -1;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return static_cast<Player&>(chr).getStateId();
    }
    return -1;
}

// ---------------------------------------------------------------------------------------------------------------------
// Tap instead of holding
// ---------------------------------------------------------------------------------------------------------------------

const s32 TAP_FRAMES = 15;   // held longer, a button works as ever
const s32 WAIT_FRAMES = 10;  // the action may begin that long after the tap

/** The button of the battle's action command that is held and then let go, 0 for the others. */
u32 GetBattleButton() {
    using namespace wld::btl;
    if (!pce::hud::IsInBattle()) {
        return 0;
    }
    const ACWork* ac = g_BattleWork->m_AC;
    const bool isOurs = ac->m_Unit != nullptr && (ac->m_Unit == g_BattleWork->getMario() || ac->m_Unit == g_BattleWork->getParty());
    if (!isOurs || ac->m_Step < AC_STEP_READY || ac->m_Result != ac::ACSTATUS_WAIT) {
        return 0;
    }
    // Gauges that the stick is held for are left out: a tap can't stand in for a direction.
    const u32 key = ac->m_MainFunc == ac::PowerGaugeMain && ac->m_PowerHoldMode == 0 ? ac->m_PowerKeys
                    : ac->m_MainFunc == ac::PowerGaugeLv2Main ? ac->m_PowerLv2Key : 0;
    return key == BTLPAD_A ? Button_A : key == BTLPAD_TRIGGERLEFT ? Button_L : key == BTLPAD_TRIGGERRIGHT ? Button_R : 0;
}

/** The buttons whose held action is under way. */
u32 GetHeldActions() {
    switch (GetPlayerState()) {
    case wld::fld::player::STATE_PARTY_ABILITY: return Button_X;
    case wld::fld::player::STATE_YOSHI_FLYING:
    case wld::fld::player::STATE_JABARA_JUMP: return Button_A;
    case wld::fld::player::STATE_KAITEN_HAMMER_START: return Button_B;
    }
    return GetBattleButton();
}

struct Tap {
    u32 button;
    bool isLatched, isSwallowed, wasDown;
    s32 heldFrames;    // of the player's own press
    s32 actionFrames;  // since the action began
    s32 wait;          // for an action to begin after a tap

    void update(u32 actions, PlayerState& pad) {
        const bool isDown = (pad.buttons & button) != 0;
        const bool isAction = (actions & button) != 0;
        actionFrames = isAction ? actionFrames + 1 : 0;
        if (isSwallowed) {
            // The tap that ends the action is not a press of its own.
            isSwallowed = isDown;
            pad.buttons &= ~button;
        } else if (isLatched) {
            if (!isAction) {
                isLatched = false;
            } else if (isDown && !wasDown) {
                isLatched = false;
                isSwallowed = true;
                pad.buttons &= ~button;
            } else {
                pad.buttons |= button;
            }
        } else if (isDown) {
            heldFrames++;
            wait = 0;
        } else {
            // The spin hammer begins only when the button is still held after a swing: letting go as it begins is a tap too.
            if (wasDown && (heldFrames <= TAP_FRAMES || (isAction && actionFrames <= TAP_FRAMES))) {
                wait = WAIT_FRAMES;
            }
            heldFrames = 0;
            if (wait > 0) {
                wait--;
                if (isAction) {
                    isLatched = true;
                    wait = 0;
                    pad.buttons |= button;
                }
            }
        }
        wasDown = isDown;
    }
};

Tap s_Taps[] = {{Button_A}, {Button_B}, {Button_X}, {Button_L}, {Button_R}};

pce::keys::Filter s_TapFilter([] { return s_TapSetting.IsOn(); }, [](PlayerState& pad) {
    const u32 actions = GetHeldActions();
    for (Tap& tap : s_Taps) {
        tap.update(actions, pad);
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// Hold to spin
// ---------------------------------------------------------------------------------------------------------------------

const s32 SPIN_WAIT = 30;          // the stick is let go that long before it turns
const s32 SPIN_MAX = 120;          // and turns at most so long
const f32 SPIN_STEP = 0.7853982f;  // an eighth of a turn a frame: the game counts steps of more than a twelfth
const s32 REST = STICK_MAX / 4;

s32 s_SpinWait;
s32 s_SpinFrames;
int s_SpinHint;  // which of the two hints of "stick_spin" (port/discover.h) the move under way has: 0 the hammer's, 1 the others'

void TurnStick(s32 frame, PlayerState& pad) {
    const f32 angle = SPIN_STEP * static_cast<f32>(frame % 8);
    pad.leftX = static_cast<s32>(cosf(angle) * STICK_MAX);
    pad.leftY = static_cast<s32>(sinf(angle) * STICK_MAX);
}

/** One of the game's lessons, which listens to its own move alone. */
bool IsLesson() {
    const Player* const mario = pce::features::GetPlayer();
    return mario != nullptr && (mario->m_LectureMode || ((mario->m_Key.keys.mask | mario->m_Key.modeMask) & wld::fld::player::KEY_JUMP) != 0);
}

/** Mario is thin and can roll up, which three turns of the stick have him do. Not while a text or a scene has him: the stick is theirs. */
bool IsThinWithTube() {
    Player* const mario = pce::features::GetPlayer();
    return mario != nullptr && (mario->m_LectureMode || mario->isFree()) && mario->m_Pera != nullptr && mario->m_Pera->m_Type == wld::chr::PERA_SLIT && !mario->m_MinigameSlitMode &&
           pce_HasMove("ITEM_KEY_ROLL");
}

// A filter made after the one above sees the button that a tap holds.
pce::keys::Filter s_SpinFilter([] { return s_SpinSetting.IsOn(); }, [](PlayerState& pad) {
    const s32 state = GetPlayerState();
    const u32 button = state == wld::fld::player::STATE_KAITEN_HAMMER_START ? Button_B
                       : state == wld::fld::player::STATE_JABARA_JUMP       ? Button_A
                       : IsThinWithTube()                                   ? Button_ZR : 0;
    const bool isAtRest = abs(pad.leftX) < REST && abs(pad.leftY) < REST;
    if (button == 0 || (pad.buttons & button) == 0 || !isAtRest) {
        // (a whole turn, or the move has begun: he knows it now, and is told no more)
        if (s_SpinFrames >= 8 || (s_SpinFrames > 0 && button == 0)) {
            portDiscoverHintDone("stick_spin", s_SpinHint);
        }
        s_SpinWait = 0;
        s_SpinFrames = 0;
        return;
    }
    s_SpinHint = button == Button_B ? 0 : 1;
    if (++s_SpinWait > SPIN_WAIT && s_SpinFrames < SPIN_MAX) {
        if (s_SpinFrames == 0) {
            portDiscoverUsed("stick_spin");
        }
        TurnStick(s_SpinFrames++, pad);
    }
});

// The key "Stick spin (hold)": the stick turns for as long as it is held, whatever move it is for. Each player's own.
s32 s_KeyFrames[4];

/** On the field, without a menu over it. Mario is busy already as he gets ready for a Spring Jump, so that he is free isn't asked. */
bool IsOnField() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    return GetPlayerState() >= 0 && field->m_StateManager != nullptr && field->m_StateManager->m_Current != nullptr &&
           field->m_StateManager->m_Current->m_Id == wld::fld::STATE_FIELD_MAIN;
}

void SpinWithKey(int player, PlayerState& pad) {
    const bool isInBattle = wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_Active;
    if ((!IsOnField() && !isInBattle) || portBindingsHeldOn(PORT_BIND_STICK_SPIN, player) == 0) {
        s_KeyFrames[player] = 0;
        return;
    }
    TurnStick(s_KeyFrames[player]++, pad);
}

pce::keys::Filter s_SpinKeyFilter([] { return pce::hud::IsInGame(); }, [](PlayerState& pad) { SpinWithKey(0, pad); });

// ---------------------------------------------------------------------------------------------------------------------
// Hold instead of mashing
// ---------------------------------------------------------------------------------------------------------------------

// Two presses in five frames are 12 in a second.
const s32 MASH_PERIOD = 5;
const bool MASH_IS_DOWN[MASH_PERIOD] = {true, false, true, false, false};

/** The buttons that a Special Move wants pressed again and again: Clock Out takes three, each for a place, Supernova A. */
u32 GetSpecialMashButtons(const wld::btl::ACWork* ac) {
    using namespace wld::btl;
    if (ac->m_BakuState == SAC_BAKU_STATE_PLAY) {
        return Button_A | Button_B | Button_X;
    }
    return ac->m_ZubaStarMainStep == SAC_ZUBASTAR_STEP_PLAY ? static_cast<u32>(Button_A) : 0;
}

/** The button or direction that a mashing command waits for now and the other one of its pair, false without a command. */
bool GetMashKeys(u32* now, u32* other) {
    using namespace wld::btl;
    if (!pce::hud::IsInBattle()) {
        return false;
    }
    const ACWork* ac = g_BattleWork->m_AC;
    const bool isOurs = ac->m_Unit != nullptr && (ac->m_Unit == g_BattleWork->getMario() || ac->m_Unit == g_BattleWork->getParty());
    // A command that first wants another button held is told by its first step.
    if (!isOurs || ac->m_Step <= AC_STEP_START || ac->m_Result != ac::ACSTATUS_WAIT) {
        return false;
    }
    if (ac->m_MainFunc == ac::RepeatDlyMain) {
        *now = ac->m_MashKey;
        *other = ac->m_MashKeys[0] == *now ? ac->m_MashKeys[1] : ac->m_MashKeys[0];
        return true;
    }
    if (ac->m_MainFunc == ac::RepeatDlyLvMain) {
        *now = ac->m_RepeatLvKey;
        *other = ac->m_RepeatLvKeys[0] == *now ? ac->m_RepeatLvKeys[1] : ac->m_RepeatLvKeys[0];
        return true;
    }
    return false;
}

/** The buttons that count for a BTLPAD_* key. */
u32 GetButtons(u32 key) {
    using namespace wld::btl;
    return (key == BTLPAD_A ? Button_A : 0) | (key == BTLPAD_B ? Button_B : 0) | (key == BTLPAD_X ? Button_X : 0) |
           (key == BTLPAD_Y ? Button_Y : 0) | (key == BTLPAD_TRIGGERLEFT ? Button_L | Button_ZL : 0) |
           (key == BTLPAD_TRIGGERRIGHT ? Button_R | Button_ZR : 0);
}

/** The direction of the left stick for a BTLPAD_* key: x, y of -1 to 1. */
bool GetDirection(u32 key, s32* x, s32* y) {
    using namespace wld::btl;
    *x = key == BTLPAD_STICK_RIGHT ? 1 : key == BTLPAD_STICK_LEFT ? -1 : 0;
    *y = key == BTLPAD_STICK_UP ? 1 : key == BTLPAD_STICK_DOWN ? -1 : 0;
    return *x != 0 || *y != 0;
}

bool IsHeld(u32 key, const PlayerState& pad) {
    s32 x, y;
    if (GetDirection(key, &x, &y)) {
        return pad.leftX * x + pad.leftY * y > STICK_MAX / 2;
    }
    return (pad.buttons & GetButtons(key)) != 0;
}

s32 s_MashFrame;

pce::keys::Filter s_MashFilter([] { return s_MashSetting.IsOn(); }, [](PlayerState& pad) {
    const u32 special = pce::hud::IsInBattle() ? GetSpecialMashButtons(wld::btl::g_BattleWork->m_AC) & pad.buttons : 0;
    if (special != 0) {
        if (!MASH_IS_DOWN[s_MashFrame++ % MASH_PERIOD]) {
            pad.buttons &= ~special;
        }
        return;
    }
    u32 now, other;
    // Of two that take turns, holding either one is enough.
    if (!GetMashKeys(&now, &other) || (!IsHeld(now, pad) && !IsHeld(other, pad))) {
        s_MashFrame = 0;
        return;
    }
    const bool isDown = MASH_IS_DOWN[s_MashFrame++ % MASH_PERIOD];
    s32 x, y;
    if (GetDirection(now, &x, &y)) {
        pad.leftX = isDown ? x * STICK_MAX : 0;
        pad.leftY = isDown ? y * STICK_MAX : 0;
        return;
    }
    pad.buttons &= ~(GetButtons(now) | GetButtons(other));
    if (isDown) {
        // One of the two shoulder buttons is enough.
        const u32 buttons = GetButtons(now);
        pad.buttons |= buttons & (~buttons + 1);
    }
});

pce::hud::Painter s_SpinNotice([](pce::hud::Canvas& canvas) {
    if (s_SpinWait > 20 && s_SpinWait <= SPIN_WAIT && (IsLesson() || portDiscoverHintIsDone("stick_spin", s_SpinHint) == 0)) {
        canvas.notice(pce::hud::GetText("HOLD_ASSIST_SPIN_NOTICE"));
    }
});

}  // namespace

void pce::hold_assist::SpinPlayersStick(int player, PlayerState* pad) {
    if (player > 0 && player < 4 && pce::hud::IsInGame()) {
        SpinWithKey(player, *pad);
    }
}
