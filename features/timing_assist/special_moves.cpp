// The help with the timing where there is no action command as such: the BINGO!'s reels, which wait for A, and the games of the
// Special Moves, each with buttons of its own.
//
// Automatic plays them: once a frame, as the battle has read the controller, the buttons and the stick are replaced by what the
// game on the screen asks for, so that it runs by its own rules. "Wider windows" and "By command type" give more time instead,
// or let a press be further off (pce_EaseSpecialMove, at the places in the games that read these numbers).
#include "encore/special_moves.h"

#include <math.h>
#include <stdlib.h>

#include <algorithm>

#include "encore/allies.h"
#include "encore/feature_events.h"
#include "crowd_control/audience.h"
#include "framework/kit.h"
#include "gfx/cam/viewproj.h"
#include "gfx/manager.h"
#include "paper_cut/fights_rules.h"
#include "port/dojo.h"
#include "port/dojo_results.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/break_slot.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/sac/constants.h"
#include "wld/btl/sac/steps.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/constants.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

using namespace wld::btl;

namespace {

namespace bui = wld::btl::ui;

enum { ASSIST_OFF, ASSIST_WIDER, ASSIST_AUTO, ASSIST_BY_TYPE };  // the setting's choices
const s32 WIDER_LEVEL = 3;
const f32 ROOM_PER_LEVEL = 0.2f;

// The reels stop as a player would stop them, one after another.
const f32 REEL_FIRST = 45.0f, REEL_NEXT = 40.0f;

const s8 STICK_FULL = 72;

struct Hands {
    u32 press = 0, hold = 0;
    s8 x = 0, y = 0;
};

f32 GetStep() { return pouch::g_PouchData->fieldTimeStep; }

/** Two frames of the game's 30 in a second for a press: true in one of them. */
bool IsPressFrame() {
    static bool isOdd = false;
    isOdd = !isOdd;
    return isOdd;
}

// ---------------------------------------------------------------------------------------------------------------------
// Sweet Treat and Sweet Feast: a star flies in an arc from where the arrow points, and the arrow swings
// ---------------------------------------------------------------------------------------------------------------------

struct Throw {
    s32 target = -1;
    f32 time = 0.0f;  // until the star is there
};
Throw s_Throws[8];

struct Arrow {
    f32 angle, speed;
    void Move(f32 step) {
        angle += speed * step;
        if (angle >= 60.0f || angle <= 0.0f) {
            angle = angle >= 60.0f ? 60.0f : 0.0f;
            speed = -speed;
        }
    }
};

/** What a star hits that leaves the hand if the stick is let go `wait` frames from now, or -1; `time`: how long it takes. */
s32 FindTarget(const ACWork* ac, s32 wait, f32* time) {
    const f32 step = GetStep();
    const f32 fall = step * (ac->m_GenkiMode == sac::GENKI_TYPE_GenkiGenki ? 1.32f : 1.98f);
    const unit::BTLUNIT* const mario = g_BattleWork->getMario();
    Arrow arrow = {ac->m_GenkiArrowAngle, ac->m_GenkiArrowSpeed};
    f32 dropped = 0.0f, delay = 7.0f;
    bool isFlying = false;
    f32 x = 0.0f, y = 0.0f, velX = 0.0f, velY = 0.0f;
    const f32 floor = mario->m_Position.get_y();
    for (s32 frame = 0; frame < 120; frame++, dropped += fall) {
        arrow.Move(step);
        if (frame < wait) {
            continue;
        }
        if (!isFlying) {
            delay -= step;
            if (delay >= 0.0f) {
                continue;
            }
            isFlying = true;
            const f32 angle = arrow.angle * 3.141592f / 180.0f;
            x = mario->m_Position.get_x() + mario->m_StatusMg * 20.0f;
            y = floor + mario->m_StatusMg * 10.0f;
            velX = cosf(angle) * 10.0f;
            velY = sinf(angle) * 10.0f;
        }
        for (f32 left = step; left > 0.0f; left -= 1.0f) {
            const f32 part = fminf(left, 1.0f);
            x += velX * part;
            y += velY * part;
            velY -= 0.15f * part;
        }
        if (x >= 250.0f || y >= 180.0f || y <= floor) {
            return -1;
        }
        s32 nearest = -1;
        f32 distance = 1.0e7f;
        for (s32 i = 0; i < SAC_GENKI_OBJECT_MAX; i++) {
            const SacGenkiObject& object = ac->m_GenkiObjects[i];
            const f32 down = object.m_Pos.get_y() - dropped;
            if (object.m_State != SAC_GENKI_OBJECT_FALL || down <= floor + 15.0f) {
                continue;
            }
            const f32 dx = x - object.m_Pos.get_x(), dy = y - down;
            if (dx * dx + dy * dy < distance) {
                distance = dx * dx + dy * dy;
                nearest = i;
            }
        }
        if (nearest < 0) {
            continue;
        }
        const s32 kind = ac->m_GenkiObjects[nearest].m_Type;
        // A star passes a mushroom at a distance, and is well inside the reach of everything else.
        if (kind == SAC_GENKI_KIND_POISON) {
            if (distance < 500.0f) {
                return -1;
            }
        } else if (distance < 400.0f && y < 140.0f) {
            *time = static_cast<f32>(frame - wait) * step;
            return nearest;
        }
    }
    return -1;
}

bool PlayGenki(const ACWork* ac, Hands* hands) {
    const f32 step = GetStep();
    for (Throw& flying : s_Throws) {
        flying.time -= step;
    }
    if (ac->m_GenkiMarioState == SAC_GENKI_MARIO_READY && ac->m_GenkiArrowSpeed != 0.0f) {
        f32 time = 0.0f;
        const s32 target = FindTarget(ac, 1, &time);
        const bool isTaken = std::any_of(std::begin(s_Throws), std::end(s_Throws),
                                         [&](const Throw& flying) { return flying.time > 0.0f && flying.target == target; });
        if (target >= 0 && !isTaken) {
            hands->hold = BTLPAD_STICK_LEFT;  // and lets go in the next frame
            hands->x = -STICK_FULL;
            for (Throw& flying : s_Throws) {
                if (flying.time <= 0.0f) {
                    flying = {target, time + 2.0f * step};
                    break;
                }
            }
        }
    }
    return ac->m_GenkiMarioState == SAC_GENKI_MARIO_READY || ac->m_GenkiMarioState == SAC_GENKI_MARIO_AIM;
}

// ---------------------------------------------------------------------------------------------------------------------
// Earth Tremor, Clock Out, Power Lift, Supernova and Showstopper
// ---------------------------------------------------------------------------------------------------------------------

bool PlayDeka(const ACWork* ac, Hands* hands) {
    if (ac->m_DekaStep != SAC_DEKA_STEP_ROUND) {
        return false;
    }
    const f32 way = GetStep() * (static_cast<f32>(ac->m_DekaResult) * 0.1f + 0.8f);
    const f32 gauge = ac->m_DekaGauge + way;
    for (const SacDekaTiming& timing : ac->m_DekaTimings) {
        if (timing.m_State == SAC_DEKA_TIMING_WAIT && timing.m_Type == SAC_DEKA_TIMING_TYPE_BUTTON && fabsf(gauge - timing.m_Pos) <= way * 0.5f) {
            hands->press = BTLPAD_A;
        }
    }
    return true;
}

bool PlayBakugame(const ACWork* ac, Hands* hands) {
    if (ac->m_BakuState != SAC_BAKU_STATE_PLAY) {
        return false;
    }
    if (IsPressFrame()) {
        // Every press fills the gauge; the button with the enemies' side throws the bomb there and leaves it there.
        hands->press = BTLPAD_A;
        for (const SacBakuButton& button : ac->m_BakuButtons) {
            if (button.m_Target == SAC_BAKU_SIDE_ENEMY) {
                hands->press = button.m_Key;
            }
        }
    }
    return true;
}

bool PlayMuki(const ACWork* ac, Hands* hands) {
    if (ac->m_MukiCursorStep < SAC_MUKI_CURSOR_READY || ac->m_MukiCursorStep > SAC_MUKI_CURSOR_PRESS_WAIT) {
        return false;
    }
    if (ac->m_MukiCursorStep != SAC_MUKI_CURSOR_READY) {
        return true;
    }
    const s32 cursor = ac->m_MukiCursorHit;
    s32 best = -1, way = 100;
    for (s32 i = 0; i < SAC_MUKI_HIT_MAX; i++) {
        const SacMukiPanel* panel = ac->m_MukiHits[i].m_Panel;
        const bool isShown = panel != nullptr && (panel->m_State == SAC_MUKI_PANEL_IN || panel->m_State == SAC_MUKI_PANEL_SHOWN_START ||
                                                  panel->m_State == SAC_MUKI_PANEL_SHOWN);
        const s32 steps = abs(i % 3 - cursor % 3) + abs(i / 3 - cursor / 3);
        if (isShown && (panel->m_Kind == SAC_MUKI_KIND_POWER || panel->m_Kind == SAC_MUKI_KIND_DEFENSE) && steps < way) {
            best = i;
            way = steps;
        }
    }
    if (best == cursor) {
        hands->press = BTLPAD_A;
    } else if (best >= 0) {
        hands->press = best % 3 > cursor % 3 ? BTLPAD_STICK_RIGHT : best % 3 < cursor % 3 ? BTLPAD_STICK_LEFT : best > cursor ? BTLPAD_STICK_DOWN : BTLPAD_STICK_UP;
    }
    return true;
}

bool PlayZubaStar(const ACWork* ac, Hands* hands) {
    if (ac->m_ZubaStarMainStep != SAC_ZUBASTAR_STEP_PLAY_START && ac->m_ZubaStarMainStep != SAC_ZUBASTAR_STEP_PLAY) {
        return false;
    }
    hands->press = IsPressFrame() ? BTLPAD_A : 0;
    return true;
}

bool PlaySuki(const ACWork* ac, Hands* hands) {
    if (ac->m_Suki.m_Step != SAC_SUKI_STEP_INPUT) {
        return false;
    }
    if (IsPressFrame()) {
        hands->press = ac->m_Suki.m_Keys[ac->m_Suki.m_Input].m_Key;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Art Attack: a loop round all the enemies, again and again
// ---------------------------------------------------------------------------------------------------------------------

struct Loop {
    s32 point = -1;
} s_Loop;
const s32 LOOP_POINTS = 12;

/** The middle and half the size of the picture that the enemies take up, in the units of the drawing. */
bool GetEnemies(f32* x, f32* y, f32* halfX, f32* halfY) {
    f32 low[2] = {1.0e6f, 1.0e6f}, high[2] = {-1.0e6f, -1.0e6f};
    gfx::Camera* const camera = g_Wld->m_GfxObj->m_Scenes[1].m_Camera3d;
    for (const unit::BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit == nullptr || unit->m_Belong != unit::BTL_BELONG_MONSTER || unit->m_Hp <= 0) {
            continue;
        }
        const f32 direction = (unit->m_Attribute & unit::UNITATTR_Ceil) ? -1.0f : 1.0f;
        const f32 size = unit->m_StatusMg;
        for (s32 corner = 0; corner < 4; corner++) {
            const f32 wide = ((corner & 1) != 0 ? 0.5f : -0.5f) * unit->m_CutWidth, high_ = ((corner & 2) != 0 ? 0.5f : -0.5f) * unit->m_CutHeight;
            const math::Vec3 place(unit->m_Position.get_x() + size * (unit->m_CutBaseOffset.get_x() + wide),
                                   unit->m_Position.get_y() + direction * size * (unit->m_CutBaseOffset.get_y() + high_), unit->m_Position.get_z());
            math::Vec3 screen(0.0f, 0.0f, 0.0f);
            if (!camera->calcScreenPos(&screen, place * bui::g_DispScale)) {
                continue;
            }
            const f32 point[2] = {screen.get_x() * 304.0f * 1.4f, screen.get_y() * 240.0f};
            for (s32 i = 0; i < 2; i++) {
                low[i] = fminf(low[i], point[i]);
                high[i] = fmaxf(high[i], point[i]);
            }
        }
    }
    *x = (low[0] + high[0]) * 0.5f;
    *y = (low[1] + high[1]) * 0.5f;
    *halfX = (high[0] - low[0]) * 0.5f;
    *halfY = (high[1] - low[1]) * 0.5f;
    return low[0] <= high[0];
}

bool PlayScissor(const ACWork* ac, Hands* hands) {
    if (ac->m_ScissorStarStone.m_Step != SAC_SCISSOR_STAR_STONE_DRAW) {
        s_Loop.point = -1;
        return false;
    }
    f32 x, y, halfX, halfY;
    if (!GetEnemies(&x, &y, &halfX, &halfY)) {
        return false;
    }
    // Round the corners of what they take up, with a little room.
    halfX = halfX * 1.35f + 15.0f;
    halfY = halfY * 1.35f + 15.0f;
    const auto getPoint = [&](s32 point, f32* px, f32* py) {
        const f32 angle = 6.283185f * static_cast<f32>(point) / static_cast<f32>(LOOP_POINTS);
        *px = x + cosf(angle) * halfX;
        *py = y + sinf(angle) * halfY;
    };
    f32 toX = 0.0f, toY = 0.0f;
    if (s_Loop.point < 0) {
        f32 nearest = 1.0e9f;
        for (s32 i = 0; i < LOOP_POINTS; i++) {
            getPoint(i, &toX, &toY);
            const f32 distance = hypotf(toX - ac->m_ScissorCursorX, toY - ac->m_ScissorCursorY);
            if (distance < nearest) {
                nearest = distance;
                s_Loop.point = i;
            }
        }
    }
    getPoint(s_Loop.point, &toX, &toY);
    if (hypotf(toX - ac->m_ScissorCursorX, toY - ac->m_ScissorCursorY) < 30.0f) {
        s_Loop.point = (s_Loop.point + 1) % LOOP_POINTS;
        getPoint(s_Loop.point, &toX, &toY);
    }
    // The cursor glides on, so what it has of its way already counts.
    const f32 dx = toX - ac->m_ScissorCursorX - ac->m_ScissorVelX * 6.0f, dy = toY - ac->m_ScissorCursorY - ac->m_ScissorVelY * 6.0f;
    const f32 length = fmaxf(hypotf(dx, dy), 1.0f);
    hands->x = static_cast<s8>(dx / length * STICK_FULL);
    hands->y = static_cast<s8>(dy / length * STICK_FULL);
    return true;
}

/** The help for Special Moves, 0 to 3. */
s32 GetLevel() {
    const s32 assist = pce::fights::GetRule("ac_attack_assist");
    if (assist == ASSIST_BY_TYPE) {
        portDojoDeclare();
        return *gPortDojoAssist[PORT_DOJO_SPECIAL];
    }
    return assist == ASSIST_WIDER ? WIDER_LEVEL : 0;
}

}  // namespace

bool pce_StopsReel(f32 time) {
    const f32 since = time - REEL_FIRST, step = GetStep();
    return pce_PlaysActionCommands() && since >= 0.0f && fmodf(since, REEL_NEXT) < step;
}

f32 pce_EaseSpecialMove(f32 room) { return room * (1.0f + ROOM_PER_LEVEL * static_cast<f32>(GetLevel())); }

void pce_PlaySpecialMove(BtlPad* pad) {
    const ACWork* const ac = g_BattleWork != nullptr ? g_BattleWork->m_AC : nullptr;
    if (ac == nullptr || !pce_PlaysActionCommands()) {
        return;
    }
    Hands hands;
    if (!PlayGenki(ac, &hands) && !PlayDeka(ac, &hands) && !PlayBakugame(ac, &hands) && !PlayMuki(ac, &hands) && !PlayZubaStar(ac, &hands) &&
        !PlaySuki(ac, &hands) && !PlayScissor(ac, &hands)) {
        return;
    }
    pad->m_Data[0].stickX = hands.x;
    pad->m_Data[0].stickY = hands.y;
    pad->m_Data[0].buttons = hands.press | hands.hold;
    pad->m_Hold[0] = hands.press | hands.hold;
    pad->m_Trigger[0] = hands.press;
}

// For a test: with PCE_BINGO=1 the slot comes in every turn and can show three Shine Sprites.
static pce::features::EachFrame s_BingoTest([] {
    static const bool isWanted = getenv("PCE_BINGO") != nullptr;
    if (isWanted && g_BattleWork != nullptr && g_BattleWork->m_Active) {
        g_BreakSlotWork.m_Flags |= bui::BATTLE_BREAKSLOT_FLAG_BLACK_PEACH2;
        for (int i = 0; i < 2; i++) {
            wld::btl::BreakSlotReel& reel = g_BreakSlotWork.m_Reels[i];
            if (reel.m_Cards != nullptr && reel.m_Item != bui::BREAKSLOT_ITEM_KIND_SHINE) {
                for (reel.m_Index = 0; reel.m_Index + 1 < reel.m_CardNum && reel.m_Cards[reel.m_Index] != bui::BREAKSLOT_ITEM_KIND_SHINE; reel.m_Index++) {
                }
                reel.m_Item = reel.m_Cards[reel.m_Index];
            }
        }
        static s32 s_Turn = -1;
        if (g_BattleWork->m_Turn != s_Turn && pce::crowd::IsAudienceReady() && pce::crowd::Do(pce::crowd::COMMAND_BINGO)) {
            s_Turn = g_BattleWork->m_Turn;
        }
    }
});
