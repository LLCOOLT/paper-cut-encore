/* Paper Mario 64's partners' battle moves, second part: the scripts (each partner's own in <name>.inc) and which move is
 * whose (sMoves). Included after begin.inc by each game's own file of the partners. */
/* The shock flash (pm64Fx 6, TTYD's port of PM64's shock hit) grows to one size whatever it hits, far bigger than
 * an enemy; PM64's is sized by the target's box, 1.25 x its width by its height - 2. Each one made here is kept
 * to that: its scale, which eases toward 8 from 0 (8 x (1 - 0.95^age)), is set each frame (after the effects have
 * stepped: the frame hook) to that curve times the target's share, the mesh's dark rim (about 180 across at a
 * 0.25 scale) round the box. */
static struct {
    EffectEntry* e;
    void* work;
    float f;
} sShock[8];

static void shockSized(EffectEntry* e, float wide, float tall) {
    const float box = wide * 1.25f > tall - 2.0f ? wide * 1.25f : tall - 2.0f;
    float f = (0.5f * box + 4.0f) / (180.0f * 0.25f * 8.0f);
    int i, at = 0;
    if (e == NULL) {
        return;
    }
    f = f < 0.03f ? 0.03f : f > 1.0f ? 1.0f : f;
    for (i = 0; i < (int)(sizeof(sShock) / sizeof(sShock[0])); i++) {
        if (sShock[i].e == NULL) {
            at = i;
            break;
        }
    }
    sShock[at].e = e;
    sShock[at].work = e->userdata;
    sShock[at].f = f;
    ((EffShockN64Work*)e->userdata)->scale = 0.0f;
}

static void shockFrame(void) {
    int i;
    for (i = 0; i < (int)(sizeof(sShock) / sizeof(sShock[0])); i++) {
        EffectEntry* e = sShock[i].e;
        if (e == NULL) {
            continue;
        }
        if (e->flags == 0 || e->userdata != sShock[i].work || e->type == NULL || strcmp(e->type, "ShockN64") != 0) {
            sShock[i].e = NULL;
            continue;
        }
        {
            EffShockN64Work* w = (EffShockN64Work*)e->userdata;
            w->scale = sShock[i].f * 8.0f * (1.0f - powf(0.95f, (float)w->age));
        }
    }
}

#include "pm64_zoom.inc" /* pm64Zoom: the race about the stage (Air Raid) */

/* pm64StatusWeapon(weapon, kind, value): weapon := a copy of it (one per kind) with the action command's result
 * in it: 1 Power/Mega Shock's paralysis chance, 2 Hurricane's blow-away chance, 3 Spook's scare (flee) chance */
static USER_FUNC(pm64StatusWeapon) {
    static BattleWeapon sCopy[3];
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    const int kind = evtGetValue(event, event->args[1]);
    const int value = evtGetValue(event, event->args[2]);
    const int v = value < 0 ? 0 : value > 100 ? 100 : value;
    BattleWeapon* w;
    if (src == NULL || kind < 1 || kind > 3) {
        return EVT_RETURN_DONE;
    }
    w = &sCopy[kind - 1];
    if (src != w) {
        memcpy(w, src, sizeof(*w));
    }
    if (kind == 1) {
        w->stopChance = (u8)v;
        w->stopTime = 3;
        w->dizzyChance = 0;
        w->dizzyTime = 0;
    } else if (kind == 2) {
        w->galeForceChance = (u8)v;
    } else {
        w->frightChance = (u8)v;
    }
    if (pm64Log()) {
        printf("[pm64] %s: chance %d\n",
               kind == 1 ? "shock paralysis" : kind == 2 ? "Hurricane blow-away" : "Spook scare", v);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], (EvtWord)w);
    return EVT_RETURN_DONE;
}

/* pm64Throw(unit, x, y, z, frames, height, row): row (a thrown thing: Lakilester's spiny) flies from over the
 * unit to (x, y, z) along an arc height units high, in frames; the script waits for it */
static USER_FUNC(pm64Throw) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    const int frames = PM64_FRAMES(evtGetValue(event, event->args[4]));
    int i;
    if (unit == NULL || (i = forcedSlot(unit, 0)) < 0) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        event->userdata[0] = 0;
        sForced[i].overlay = (signed char)evtGetValue(event, event->args[6]);
    }
    event->userdata[0]++;
    {
        const float t = (float)event->userdata[0] / (float)(frames > 0 ? frames : 1);
        const float sx = 0.0f, sy = 30.0f; /* (from over his head) */
        const float tx = (float)evtGetValue(event, event->args[1]) - unit->position.x;
        const float ty = (float)evtGetValue(event, event->args[2]) - unit->position.y;
        const float tz = (float)evtGetValue(event, event->args[3]) - unit->position.z;
        const float h = (float)evtGetValue(event, event->args[5]);
        sForced[i].ox = sx + (tx - sx) * t;
        sForced[i].oy = sy + (ty - sy) * t + 4.0f * h * t * (1.0f - t);
        sForced[i].oz = tz * t + 2.0f;
    }
    if (event->userdata[0] >= frames) {
        sForced[i].overlay = -1;
        sForced[i].ox = sForced[i].oy = sForced[i].oz = 0.0f;
        return EVT_RETURN_DONE;
    }
    return EVT_RETURN_BLOCK;
}

/* --- the rest of the moves, each its own: PM64's choreography, TTYD's action commands (the host move's kind
 * of command where PM64's is the same kind), the damage rules TTYD's (PM64's numbers by rank: sMoves) */

/* the start of an attack: its target(s), the weapon (LW(12)), declared at one (declare: AttackDeclare) or all */
#define PM64_BEGIN(declare)                                                                                   \
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))                                                              \
    IF_INT_EQUAL(LW(3), -1)                                                                                   \
        GOTO(99)                                                                                              \
    END_IF                                                                                                    \
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))                                            \
    CALL(btlevtcmd_WeaponAftereffect, LW(12))                                                                 \
    declare CALL(btlevtcmd_WaitGuardMove)                                                                     \
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)                                                       \
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
#define PM64_ONE CALL(btlevtcmd_AttackDeclare, BTL_UNIT_SELF, LW(3), LW(4))
#define PM64_ALL CALL(btlevtcmd_AttackDeclareAll, BTL_UNIT_SELF)

/* the end: standing again, facing the way it does, the badges' after-attack effects, the wait */
static USER_FUNC(pm64ReleaseDamage);
#define PM64_END                                                                                              \
    LABEL(99)                                                                                                 \
    CALL(pm64ReleaseDamage)                                                                                   \
    CALL(pm64Fx, 0, BTL_UNIT_SELF, 0)                                                                         \
    CALL(pm64SetAnim, BTL_UNIT_SELF, -1, -1)                                                                  \
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_STAY)                                      \
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)                                                         \
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)                                                              \
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)                                                             \
    RETURN

/* The help texts the PM64 moves borrow from TTYD moves with the same command, by the game's own message tags
 * (so a row that changes a host weapon's text never changes these; every one in all the game's languages).
 * Each matches the command its moves set up and PM64's own tip for that move, or,
 * where TTYD has no such command, the nearest one TTYD has and the text for what it really asks
 * (tools/port/ac_help_lint.py checks the rows against PM64's tips). */
static BattleWeapon sPm64HelpLights = {.acHelpMsg = "msg_ac_wonder_egg"}; /* Mini-Egg: "Press A when (light)
                                                                             lights up!" (three lights) */
static BattleWeapon sPm64HelpFill = {.acHelpMsg = "msg_ac_madowaseru"}; /* Tease: hold A to fill, don't overflow */
static BattleWeapon sPm64HelpMashLeft = {.acHelpMsg = "msg_ac_tsuranuki_koura"}; /* Shell Slam: tilt left again
                                                                                    and again */
static BattleWeapon sPm64HelpAB = {.acHelpMsg = "msg_ac_chuchurina_kiss"}; /* Smooch: A and B by turns */

/* The speed-up the player may choose ("Faster action commands", ac_fast_timing: off by default, so PM64's own
 * lengths are the default): a command's time, 3/4 of PM64's */
static int pm64AcFrames(int frames) {
    return portGameplus("ac_fast_timing") ? frames * 3 / 4 : frames;
}

#ifndef PM64_OWN_COMMANDS /* (a game whose commands are its own has these two of its own) */
/* pm64AcTime(i): the command's parameter i (its time) by the player's choice of speed (pm64AcFrames). Called the
 * same frame as SetupAC. */
static USER_FUNC(pm64AcTime) {
    BattleActions* ac = &_battleWorkPointer->actionCommands;
    const int i = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    ac->params[i] = pm64AcFrames(ac->params[i]);
    return EVT_RETURN_DONE;
}

/* pm64AcMeter(frames, tick): the mash gauge just set up (TTYD's kind 6, by PM64_AC_MASH, PM64_AC_MASH_LEFT,
 * BOW_AC_FLICK, WATT_AC_MASH or LAKI_AC_MASH) made PM64's meter: its time PM64's (frames, 30 fps), each press
 * adding PM64's step (hundredths of a percent) scaled by PM64's difficulty table (130, 120,
 * 110, 100, 90, 80, 70% from the easiest to the hardest: TTYD's command level 3, no Simplifiers, is PM64's
 * Standard, 100%), and draining as PM64's does by how full it is (ac_repeatedly_lv.c's PM64 meter flag). An A-and-B
 * input (Smooch's, by turns) halves the tick: PM64 wants both at once, one tick for the pair. Before this the TTYD
 * gains (Bob-ombast's, Shell Slam's) stood in, which asked 1.3 to 2.7 times PM64's press rate (Bow's Smack could
 * hardly be filled). Called the same frame as SetupAC: the command reads its parameters on the next. */
static USER_FUNC(pm64AcMeter) {
    static const int kPct[7] = {130, 120, 110, 100, 90, 80, 70};
    BattleActions* ac = &_battleWorkPointer->actionCommands;
    const int frames = evtGetValue(event, event->args[0]);
    int tick = evtGetValue(event, event->args[1]);
    int level = BattleActionCommandGetDifficulty(_battleWorkPointer);
    (void)isFirstCall;
    level = level < 0 ? 0 : level > 6 ? 6 : level;
    if (ac->params[0] >= 11 && ac->params[0] <= 15) {
        tick /= 2;
    }
    ac->params[1] = pm64AcFrames(frames * 2);
    ac->params[3] = tick * kPct[level] / 100;
    ac->params[4] = 0;
    ac->acFlags |= 0x80; /* (REPEATEDLY_LV_PM64_METER) */
    printf("[pm64] meter: %d frames, %d.%02d%% a press (level %d)\n", (int)ac->params[1], (int)ac->params[3] / 100,
           (int)ac->params[3] % 100, level);
    return EVT_RETURN_DONE;
}
#endif

/* the action commands, set up (StartAC to run them): */
/* PM64's three-chances command (Water Block, Turbo Charge, Cloud Nine): three lights come on one after another
 * and A is pressed as each one does; a press just before a light loses that one. TTYD's: Mini-Egg's three lights
 * along a bar filling in PM64's frames (PM64_FRAMES of them), A as each comes on. AcGetOutputParam 0 (after
 * ResultAC): how many were caught (0-3). PM64's result is that plus one: the turns the buff lasts, 1 to 4 */
#define PM64_AC_THREE_LIGHTS(frames)                                                                          \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcSetParamAll, 0, PM64_FRAMES(frames), 3, 0, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR) \
    CALL(btlevtcmd_AcSetFlag, 0)                                                                              \
    CALL(btlevtcmd_AcSetOutputParam, 1, 0)                                                                    \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 20, 1, 60)                                                         \
    CALL(pm64AcTime, 1)
/* a timed press as the move lands (Headbonk's) */
#define PM64_AC_TIMED                                                                                         \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 1, 1, 0)
/* (its window, once the move is there) */
#define PM64_AC_TIMED_WINDOW                                                                                  \
    CALL(btlevtcmd_ac_timing_flag_onoff, 1, 1)                                                                \
    CALL(btlevtcmd_ac_timing_get_success_frame, LW(0))                                                        \
    DIVIDE(LW(0), 2)                                                                                          \
    WAIT_FRAMES(LW(0))                                                                                        \
    CALL(btlevtcmd_ac_timing_flag_onoff, 0, 1)                                                                \
    CALL(btlevtcmd_ResultAC)
/* hold A, let go when the light comes on (Bobbery's Bomb's gauge in PM64's timing: held, it fills in 65
 * PM64 frames (154 a frame), then the light: let go within its difficulty table's frames + 2, {9 .. 3} + 2 at 30
 * fps, here doubled: 16 frames at the normal level, 12 at Expert) */
#define PM64_AC_HOLD_A                                                                                        \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(1), 22)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(1), 20)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(1), 18)                                                                                  \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(1), 16)                                                                                  \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(1), 14)                                                                                  \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(1), 12)                                                                                  \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(1), 10)                                                                                  \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, 2, PM64_FRAMES(65), LW(1), 0, 100, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)   \
    CALL(btlevtcmd_AcSetFlag, 15)                                                                             \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 15, 1, 0)                                                          \
    CALL(pm64AcTime, 1)
/* hold the stick left, let go when the light comes on (Shell Toss's gauge; its marker's speed set so the middle's
 * +-12 lasts PM64's hammer window: its table {11 .. 5} PM64 frames, doubled, 16 frames at the normal level and 12
 * at Expert; TTYD's own Shell Toss speeds had left 10 and 4) */
#define PM64_AC_HOLD_LEFT                                                                                     \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(0), 360)                                                                                 \
        SET_VALUE(LW(1), 109)                                                                                 \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(0), 280)                                                                                 \
        SET_VALUE(LW(1), 120)                                                                                 \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(0), 240)                                                                                 \
        SET_VALUE(LW(1), 133)                                                                                 \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(0), 200)                                                                                 \
        SET_VALUE(LW(1), 150)                                                                                 \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(0), 200)                                                                                 \
        SET_VALUE(LW(1), 171)                                                                                 \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(0), 200)                                                                                 \
        SET_VALUE(LW(1), 200)                                                                                 \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(0), 200)                                                                                 \
        SET_VALUE(LW(1), 240)                                                                                 \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, 2, LW(0), 0, 1, LW(1), EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)               \
    CALL(btlevtcmd_AcSetFlag, 3)                                                                              \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 19, 1, 60)
/* mash to fill the gauge (Bob-ombast's); AcGetOutputParam 1: how full. PM64_AC_MASH presses A (PM64's mash-A
 * meters: Dizzy Shell, Air Lift, Bombette's); PM64_AC_MASH_LEFT tilts the stick left and lets go, again and again
 * (input 7, Shell Slam's: PM64's push-left meters, Fire Shell and Air Raid) */
#define PM64_AC_MASH PM64_AC_MASH_IN(1)
#define PM64_AC_MASH_LEFT PM64_AC_MASH_IN(7)
#define PM64_AC_MASH_IN(input)                                                                                \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(0), 300)                                                                                 \
        SET_VALUE(LW(1), 20)                                                                                  \
        SET_VALUE(LW(2), 20)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(0), 270)                                                                                 \
        SET_VALUE(LW(1), 18)                                                                                  \
        SET_VALUE(LW(2), 22)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(0), 255)                                                                                 \
        SET_VALUE(LW(1), 17)                                                                                  \
        SET_VALUE(LW(2), 23)                                                                                  \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(0), 225)                                                                                 \
        SET_VALUE(LW(1), 16)                                                                                  \
        SET_VALUE(LW(2), 24)                                                                                  \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(0), 210)                                                                                 \
        SET_VALUE(LW(1), 15)                                                                                  \
        SET_VALUE(LW(2), 26)                                                                                  \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(0), 180)                                                                                 \
        SET_VALUE(LW(1), 14)                                                                                  \
        SET_VALUE(LW(2), 28)                                                                                  \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(0), 150)                                                                                 \
        SET_VALUE(LW(1), 13)                                                                                  \
        SET_VALUE(LW(2), 28)                                                                                  \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, input, LW(0), 178, LW(1), LW(2), 15, 46, EVT_NULLPTR)                       \
    CALL(btlevtcmd_AcSetGaugeParam, 45, 75, 100, 100)                                                         \
    CALL(btlevtcmd_AcSetFlag, 64)                                                                             \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)
/* hold A and let go in the gauge's top (Tease's); AcGetOutputParam 1: the chance it gives */
#define PM64_AC_GAUGE                                                                                         \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcSetFlag, 41)                                                                             \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(0), 3)                                                                                   \
        SET_VALUE(LW(1), 50)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(0), 4)                                                                                   \
        SET_VALUE(LW(1), 80)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(0), 5)                                                                                   \
        SET_VALUE(LW(1), 100)                                                                                 \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(0), 7)                                                                                   \
        SET_VALUE(LW(1), 100)                                                                                 \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(0), 8)                                                                                   \
        SET_VALUE(LW(1), 110)                                                                                 \
        CALL(btlevtcmd_AcSetFlag, 49)                                                                         \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(0), 10)                                                                                  \
        SET_VALUE(LW(1), 120)                                                                                 \
        CALL(btlevtcmd_AcSetFlag, 49)                                                                         \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(0), 12)                                                                                  \
        SET_VALUE(LW(1), 130)                                                                                 \
        CALL(btlevtcmd_AcSetFlag, 49)                                                                         \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, 1, 240, 178, LW(0), LW(1), 100, 1, EVT_NULLPTR)                             \
    CALL(btlevtcmd_AcSetGaugeParam, 34, 68, 100, 100)                                                         \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)

/* Stylish windows ("Stylish moves", pm64_stylish, pm64_link.cpp; on by default): TTYD's Stylish press in each of
 * the PM64 partners' attacks, once its hits are done, as the partner bounces back, lands or pauses. TTYD's own
 * check (BattleAcrobatStart/Main: A in the window, Timing Tutor's "!", Simplifier's press), its reward (the
 * weapon's Star Power multiplier, the crowd's cheer and "Nice" sign) and, online, its sync (ACRGetResult's). A good
 * press: a full turn about y. Off: no window, the move as before. */
static int pm64StylishOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("pm64_stylish", 1, 0, 1); /* (pm64_link.cpp's toggle; declared here too) */
    }
    return sOn != NULL && *sOn != 0;
}

/* the window this move armed: 0 none, 1 open, 2 decided; its arming event (gone: decided) */
static int sStylishState;
static int sStylishEvent;

/* pm64StylishArm(at, len): the window opens at frame at and stays len frames (at 0: a press in the 6 frames before
 * counts as too early); blocks until the press or its end (a sibling's, PM64_STYLISH_ARM, while the move goes on) */
static USER_FUNC(pm64StylishArm) {
    BattleWork* wp = _battleWorkPointer;
    if (isFirstCall) {
        const int at = evtGetValue(event, event->args[0]);
        const int len = evtGetValue(event, event->args[1]);
        sStylishState = 0;
        if (wp == NULL || !pm64StylishOn() || evtUnit(event, BTL_UNIT_SELF) == NULL) {
            return EVT_RETURN_DONE;
        }
        BattleAcrobatStart(wp, BattleTransID(event, BTL_UNIT_SELF), at, at + len, at + len, at > 0 ? 0 : 6);
        sStylishState = 1;
        sStylishEvent = event->eventId;
        portDiscoverReady("pm64_stylish");
        if (pm64Log()) {
            printf("[pm64] Stylish window: frames %d-%d\n", at, at + len);
            fflush(stdout);
        }
    }
    if (sStylishState != 1 || wp == NULL) {
        return EVT_RETURN_DONE;
    }
    {
        /* tests: TTYD_PM64_STYLISH_AUTO=1 every window pressed in time, as it opens (the debug Auto Command badge
           can't be given to a test's partner) */
        static int sAuto = -1;
        if (sAuto < 0) {
            const char* v = getenv("TTYD_PM64_STYLISH_AUTO");
            sAuto = v != NULL && v[0] != '\0' && v[0] != '0';
        }
        if (sAuto && wp->stylishCurFrame >= wp->stylishWindowStart) {
            wp->stylishResult = 2;
            sStylishState = 2;
            return EVT_RETURN_DONE;
        }
    }
    if (BattleAcrobatMain(wp) == EVT_RETURN_BLOCK) {
        return EVT_RETURN_BLOCK;
    }
    sStylishState = 2;
    return EVT_RETURN_DONE;
}

/* pm64StylishWait(out): out 1 when this move armed a window (waits for it to be decided first), else 0 */
static USER_FUNC(pm64StylishWait) {
    (void)isFirstCall;
    if (sStylishState == 1 && evtCheckID(sStylishEvent)) {
        return EVT_RETURN_BLOCK;
    }
    evtSetValue(event, event->args[0], sStylishState != 0);
    sStylishState = 0;
    return EVT_RETURN_DONE;
}

/* pm64StylishSpin(unit, frames): a full turn about y over frames (then the turn it had); a good press's, and its
 * mark (Things to try: used) */
static USER_FUNC(pm64StylishSpin) {
    static float sY;
    BattleUnit* unit = evtUnit(event, event->args[0]);
    const int frames = evtGetValue(event, event->args[1]);
    if (unit == NULL || frames <= 0) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        sY = unit->rotation.y;
        event->userdata[0] = 0;
        portDiscoverUsed("pm64_stylish");
        if (pm64Log()) {
            printf("[pm64] Stylish!\n");
            fflush(stdout);
        }
    }
    event->userdata[0]++;
    if (event->userdata[0] >= frames) {
        unit->rotation.y = sY;
        return EVT_RETURN_DONE;
    }
    unit->rotation.y = sY + 360.0f * (float)event->userdata[0] / (float)frames;
    return EVT_RETURN_BLOCK;
}

/* the window, armed as the move goes on (at, len: pm64StylishArm's) */
#define PM64_STYLISH_ARM(at, len)                                                                             \
    BEGIN_SIBLING_EVENT                                                                                       \
        CALL(pm64StylishArm, at, len)                                                                         \
    END_SIBLING_EVENT
/* its result, later in the move (after the window's end; nothing when none was armed): a good press the
 * Stylish's reward and the turn, else the crowd's no-try. Uses LW(0). */
#define PM64_STYLISH_GET                                                                                      \
    CALL(pm64StylishWait, LW(0))                                                                              \
    IF_INT_EQUAL(LW(0), 1)                                                                                    \
        CALL(btlevtcmd_ACRGetResult, LW(0), EVT_NULLPTR)                                                      \
        IF_INT_GREATER_OR_EQUAL(LW(0), 2)                                                                     \
            CALL(btlevtcmd_AudienceDeclareAcrobatResult, LW(12), 1, 0, 0, 0)                                  \
            CALL(pm64StylishSpin, BTL_UNIT_SELF, 16)                                                          \
        ELSE                                                                                                  \
            CALL(evt_audience_acrobat_notry)                                                                  \
        END_IF                                                                                                \
    END_IF
/* a window now, the move waiting on it (as the partner lands or arrives: a press as it does) */
#define PM64_STYLISH_NOW(len)                                                                                 \
    CALL(pm64StylishArm, 0, len)                                                                              \
    PM64_STYLISH_GET

/* tests (TTYD_PM64_LOG): pm64MissLog(unit, pre-check): a hit the pre-check turned away (dodged, intangible,
 * ...) logged, as portPm64HitLog logs the ones dealt */
static USER_FUNC(pm64MissLog) {
    const BattleUnit* unit = BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, evtGetValue(event, event->args[0])));
    if (pm64Log()) {
        printf("[pm64] hit on %s turned away: pre-check %d\n",
               unit != NULL && unit->kindParams != NULL && unit->kindParams->name != NULL ? unit->kindParams->name : "?",
               (int)evtGetValue(event, event->args[1]));
        fflush(stdout);
    }
    return EVT_RETURN_DONE;
}

/* tests (TTYD_PM64_LOG): pm64Trace(what, a, b, c): a move's command outcome logged ("[pm64] Shell Shot: ...") */
static USER_FUNC(pm64Trace) {
    (void)isFirstCall;
    if (pm64Log()) {
        printf("[pm64] %s: %d %d %d\n", (const char*)evtGetValue(event, event->args[0]),
               (int)evtGetValue(event, event->args[1]), (int)evtGetValue(event, event->args[2]),
               (int)evtGetValue(event, event->args[3]));
        fflush(stdout);
    }
    return EVT_RETURN_DONE;
}

/* pm64UnitHp(unit, out hp): the unit's HP, -1 when it is gone (btlevtcmd_GetHp without the NULL unit) */
static USER_FUNC(pm64UnitHp) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    (void)isFirstCall;
    evtSetValue(event, event->args[1], unit != NULL ? unit->currentHp : -1);
    return EVT_RETURN_DONE;
}

/* pm64KoAt0(unit, part): a unit an earlier hit of the move (not its last) took to 0 HP is knocked out, with no
 * hit of its own: no damage, no pre-check, no counter on the attacker (BattleCheckDamage's own KO at 0 HP: a last
 * hit, through BattleDamageDirect, with nothing dealt). Nothing when it still has HP or is gone. */
static USER_FUNC(pm64KoAt0) {
    BattleUnit* self = evtUnit(event, BTL_UNIT_SELF);
    BattleUnit* unit = evtUnit(event, event->args[0]);
    (void)isFirstCall;
    if (unit == NULL || unit->currentHp > 0) {
        return EVT_RETURN_DONE;
    }
    if (pm64Log()) {
        printf("[pm64] a 0-HP target knocked out with no hit of its own\n");
        fflush(stdout);
    }
    BattleDamageDirect(self != NULL ? self->unitId : -5, unit, BtlUnit_GetPartsPtr(unit, evtGetValue(event, event->args[1])),
                       0, 0, DAMAGE_FLAG_LAST_HIT | DAMAGE_HIT_STATUS_ONLY, 0, 0);
    return EVT_RETURN_DONE;
}

/* One hit on LW(3)/LW(4) with weapon LW(12), the command's result in: a dodge (LW(5) -1), or the damage with
 * the Nice/Good rating when the command went well (LW(15) counts those). sHitEvt rolls the hit (a sweep's or
 * sHitAllEvt's next target); sHitCheckedEvt follows a move's own CommandPreCheckDamage that already came back 1,
 * so it does not roll the accuracy again (only an evasive, invisible or intangible target still turns it away). */
#define PM64_HIT_EVT(name, preflags)                                                                          \
    static EVT_BEGIN(name)                                                                                    \
        CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), preflags, LW(6))                  \
        IF_INT_NOT_EQUAL(LW(6), 1)                                                                            \
            CALL(pm64MissLog, LW(3), LW(6))                                                                   \
            IF_INT_EQUAL(LW(6), 3)                                                                            \
                CALL(btlevtcmd_StartAvoid, LW(3), 38)                                                         \
            END_IF                                                                                            \
            IF_INT_EQUAL(LW(6), 6)                                                                            \
                CALL(btlevtcmd_StartAvoid, LW(3), 39)                                                         \
            END_IF                                                                                            \
            IF_INT_EQUAL(LW(6), 2)                                                                            \
                CALL(btlevtcmd_StartAvoid, LW(3), 40)                                                         \
            END_IF                                                                                            \
            SET_VALUE(LW(5), -1)                                                                              \
            RETURN                                                                                            \
        END_IF                                                                                                \
        CALL_CHILD(sHitDealEvt)                                                                               \
        RETURN                                                                                                \
    EVT_END()

static EVT_BEGIN(sHitDealEvt)
    CALL(btlevtcmd_GetResultAC, LW(0))
    IF_BITS_SET(LW(0), 2)
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        IF_INT_GREATER_OR_EQUAL(LW(6), 0)
            CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
            ADD(LW(15), 1)
        END_IF
    ELSE
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
    END_IF
    RETURN
EVT_END()

PM64_HIT_EVT(sHitEvt, DAMAGE_FLAG_LAST_HIT)
PM64_HIT_EVT(sHitCheckedEvt, DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_ALWAYS_HIT)

/* Every target from LW(3)/LW(4) on, one after another LW(11) frames apart: effect LW(13) on it (pm64Fx; -1
 * none), a beam LW(14) to it from the partner (pm64Beam; 0 none), the hit; the rating once if none went well */
static EVT_BEGIN(sHitAllEvt)
    SET_VALUE(LW(15), 0)
    LABEL(10)
    CALL(pm64Fx, LW(13), LW(3), 12)
    IF_INT_NOT_EQUAL(LW(14), 0)
        CALL(pm64Beam, LW(14), BTL_UNIT_SELF, LW(3), 18)
    END_IF
    CALL_CHILD(sHitEvt)
    MULTIPLY(LW(11), 2) /* (PM64's frames apart: PM64_FRAMES) */
    WAIT_FRAMES(LW(11))
    DIVIDE(LW(11), 2)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    IF_INT_NOT_EQUAL(LW(3), -1)
        GOTO(10)
    END_IF
    IF_INT_EQUAL(LW(15), 0)
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    RETURN
EVT_END()

/* the camera on the partner, or following it to the target */
#define PM64_CAM_SELF                                                                                         \
    CALL(evt_btl_camera_set_mode, 0, 7)                                                                       \
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, BTL_UNIT_SELF)                                     \
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)                                                                \
    CALL(evt_btl_camera_set_zoom, 0, 250)
#define PM64_CAM_TARGET                                                                                       \
    CALL(evt_btl_camera_set_mode, 0, 11)                                                                      \
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))                              \
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)                                                                \
    CALL(evt_btl_camera_set_zoom, 0, 300)
#define PM64_CAM_STAGE                                                                                        \
    CALL(evt_btl_camera_set_mode, 0, 0)                                                                       \
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)                                                                \
    CALL(evt_btl_camera_set_posoffset, 0, 0, 0, 0)
#define PM64_FACE_TARGET                                                                                      \
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))                       \
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
/* a dodged hit's reaction (LW(5): CommandPreCheckDamage's result) */
#define PM64_AVOID                                                                                            \
    IF_INT_EQUAL(LW(5), 3)                                                                                    \
        CALL(btlevtcmd_StartAvoid, LW(3), 38)                                                                 \
    END_IF                                                                                                    \
    IF_INT_EQUAL(LW(5), 6)                                                                                    \
        CALL(btlevtcmd_StartAvoid, LW(3), 39)                                                                 \
    END_IF                                                                                                    \
    IF_INT_EQUAL(LW(5), 2)                                                                                    \
        CALL(btlevtcmd_StartAvoid, LW(3), 40)                                                                 \
    END_IF
/* a single hit's end: the rating if it didn't go well, the audience's Star Power */
#define PM64_ONE_DONE                                                                                         \
    IF_INT_EQUAL(LW(15), 0)                                                                                   \
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)                                                   \
    END_IF                                                                                                    \
    CALL(btlevtcmd_StopAC)                                                                                    \
    CALL(evt_audience_ap_recovery)                                                                            \
    CALL(btlevtcmd_InviteApInfoReport)
/* home again, as row anim (flying, floating, running), at speed */
#define PM64_HOME(anim, speed)                                                                                \
    PM64_CAM_STAGE                                                                                            \
    CALL(pm64SetAnim, BTL_UNIT_SELF, anim, -1)                                                                \
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(speed))                                            \
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))                                            \
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
/* bounced up and back off the target, as row anim */
#define PM64_BOUNCE(anim, back, frames)                                                                       \
    CALL(pm64SetAnim, BTL_UNIT_SELF, anim, -1)                                                                \
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(0.5f))                                             \
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))                                                \
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), back)                                              \
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, EVT_NULLPTR, LW(1), EVT_NULLPTR)                                \
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), PM64_FRAMES(frames), -1)

/* A move's damage set by its script this use (pm64GaugeDamage, pm64BombDamage): portPm64BattleCosts re-wears
 * the worn weapons every frame, so wear() lays this back on until PM64_END lets it go (hits frames apart, Mega
 * Bomb's, Air Raid's, keep it). */
static struct {
    const BattleWeapon* w;
    u32 v[6];
    int owner; /* (pm64Owner: let go once that event is gone, a move cut short by a counter included) */
} sHeldDmg;

static void pm64HoldDamage(EventEntry* event, const BattleWeapon* w) {
    int i;
    sHeldDmg.w = w;
    sHeldDmg.owner = pm64Owner(event, evtUnit(event, BTL_UNIT_SELF));
    for (i = 0; i < 6; i++) {
        sHeldDmg.v[i] = w->hpDamageWork[i];
    }
}

static USER_FUNC(pm64ReleaseDamage) {
    sHeldDmg.w = NULL;
    sHeldDmg.owner = 0;
    return EVT_RETURN_DONE;
}

/* Each frame (portPm64BattleCosts): what a move left that its PM64_END never undid (the move's event ended
 * early: a counter, a superguard, a battle torn down) let go. Out of battle all of it goes. */
static void bowBattleOver(void);
static void pm64MovesFrame(void) {
    const int out = gp == NULL || !gp->inBattle || _battleWorkPointer == NULL;
    int i;
    briefFrame(out);
    if (out) {
        bowBattleOver();
    }
    for (i = 0; i < (int)(sizeof(sForced) / sizeof(sForced[0])); i++) {
        if (sForced[i].unit != NULL) {
            if (out || sForced[i].owner == 0 || !evtCheckID(sForced[i].owner)) {
                if (sForced[i].anim >= 0 && pm64Log()) {
                    printf("[pm64] row %d left by an ended move cleared%s\n", sForced[i].anim, out ? " (battle over)" : "");
                    fflush(stdout);
                }
                forcedClear(i);
            }
        }
    }
    {
        /* (the frame a battle starts or ends: a battle's effects were all freed with it (effAutoRelease), so a
           held one is only forgotten, never deleted: its pool entry and userdata may be another effect's now) */
        static int sWasIn = -1;
        const int in = gp != NULL && gp->inBattle;
        if (in != sWasIn) {
            sWasIn = in;
            for (i = 0; i < HELD_COUNT; i++) {
                heldForget(i);
            }
        }
    }
    for (i = 0; i < HELD_COUNT; i++) {
        /* (one that ended on its own is forgotten at once, the first frame its entry is free or another's: a later
           effect of the same type that takes the entry and the same userdata is not mistaken for it) */
        if (sHeld[i].e != NULL && !heldOurs(i)) {
            heldForget(i);
        }
        if (sHeld[i].e != NULL && (out || sHeld[i].owner == 0 || !evtCheckID(sHeld[i].owner))) {
            heldEnd(i);
        }
    }
    if (sHeldDmg.w != NULL && (out || sHeldDmg.owner == 0 || !evtCheckID(sHeldDmg.owner))) {
        sHeldDmg.w = NULL;
        sHeldDmg.owner = 0;
    }
    if (out) {
        for (i = 0; i < (int)(sizeof(sShock) / sizeof(sShock[0])); i++) {
            sShock[i].e = NULL;
        }
    }
}

static int selectedMove(void);

/* the unit is a partner using a worn PM64 move: any side's (a versus fight's other side included), not only
 * the alliance-0 partner's */
static int pm64MoveUser(const BattleUnit* unit) {
    return unit->currentKind >= TYPE_PARTNER_MIN && unit->currentKind < TYPE_PARTNER_MAX && selectedMove() >= 0;
}

/* portPartnerMoveCut (partner_move_cut_pc.c): the attacker's event is ended by a hit on it (a counter: spiky,
 * fiery, electric, poison, Payback, ...; or anything else in the middle), so a PM64 move's PM64_END will not run.
 * Its leftovers go now, before the hurt plays: the row (the hurt pose shows), the held effects and damage. */
static void bowMarioStands(void);

void portPm64MoveCut(BattleUnit* attacker) {
    int i;
    if (attacker == NULL || _battleWorkPointer == NULL || !pm64MoveUser(attacker)) {
        return;
    }
    if (pm64Log()) {
        printf("[pm64] move cut short by a hit: its leftovers cleared\n");
        fflush(stdout);
    }
    i = forcedSlot(attacker, 0);
    if (i >= 0) {
        forcedClear(i);
    }
    for (i = 0; i < HELD_COUNT; i++) {
        heldEnd(i);
    }
    sHeldDmg.w = NULL;
    sHeldDmg.owner = 0;
    bowMarioStands();
}

/* pm64GaugeDamage(weapon, fill 0-100, base, per): the weapon's damage this time, by how full the gauge got (PM64's
 * moves whose damage is the meter's, not the rank's): base + fill / per, on every rank and result */
static USER_FUNC(pm64GaugeDamage) {
    BattleWeapon* w = (BattleWeapon*)evtGetValue(event, event->args[0]);
    const int fill = evtGetValue(event, event->args[1]);
    const int base = evtGetValue(event, event->args[2]);
    const int per = evtGetValue(event, event->args[3]);
    int i;
    if (w != NULL && w->hpDamageFn == weaponGetPowerFromPartyAttackLv && per > 0) {
        for (i = 0; i < 6; i++) {
            w->hpDamageWork[i] = (u32)(base + (fill < 0 ? 0 : fill > 100 ? 100 : fill) / per);
        }
        pm64HoldDamage(event, w);
    }
    return EVT_RETURN_DONE;
}

static int weaponRank(const BattleWeapon* w);

/* pm64WeaponRank(weapon, out): the rank (0-2) of the PM64 partner using it */
static USER_FUNC(pm64WeaponRank) {
    evtSetValue(event, event->args[1], weaponRank((const BattleWeapon*)evtGetValue(event, event->args[0])));
    return EVT_RETURN_DONE;
}

/* --- each partner's own move scripts, one file each in pm64_moves/ */
#include "goombario.inc"
#include "kooper.inc"
#include "bombette.inc"
#include "parakarry.inc"
#include "watt.inc"
#include "sushie.inc"
#include "lakilester.inc"

/* --- Bow (on Vivian): Smack and Fan Smack (Shade Fist, Infatuate), Outta Sight (Veil), Spook (Fiery Jinx). Each
 * plays the move as Paper Mario 64 shows it, written in TTYD's script commands. PM64's battles run 30 frames a
 * second and TTYD's 60, so every PM64 wait and flight here is twice as many frames, every per-frame step half. */

/* pm64BowSlaps(progress, rank, fan, out): the slaps PM64's Smack command earns (one, and one more for each of the
 * rank's marks the meter passed): Normal 40/70/99, Super 35/60/80/99, Ultra 35/35/60/80/99 (Fan Smack at Ultra
 * 35/60/80/99) */
static USER_FUNC(pm64BowSlaps) {
    static const signed char kNormal[] = {40, 70, 99, -1}, kSuper[] = {35, 60, 80, 99, -1};
    static const signed char kUltra[] = {35, 35, 60, 80, 99, -1};
    const int progress = evtGetValue(event, event->args[0]), rank = evtGetValue(event, event->args[1]);
    const int fan = evtGetValue(event, event->args[2]);
    const signed char* t = rank <= 0 ? kNormal : rank == 1 || fan ? kSuper : kUltra;
    int tier = 0;
    (void)isFirstCall;
    while (t[tier] >= 0 && progress >= t[tier]) {
        tier++;
    }
    if (pm64Log()) {
        printf("[pm64] Bow: %s, gauge %d, rank %d, %d slaps\n", fan ? "Fan Smack" : "Smack", progress, rank,
               tier + 1);
        fflush(stdout);
    }
    evtSetValue(event, event->args[3], tier + 1);
    return EVT_RETURN_DONE;
}

/* pm64Fly(unit, x, y, z, frames, arc, ease): the unit flies there in frames, arc units up at the middle, eased in
 * and out (ease 1) or not (0); the script waits */
static USER_FUNC(pm64Fly) {
    BattleUnit* unit = evtUnit(event, event->args[0]);
    const int frames = evtGetValue(event, event->args[4]);
    float t, k;
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        event->userdataf[0] = unit->position.x;
        event->userdataf[1] = unit->position.y;
        event->userdataf[2] = unit->position.z;
        event->userdata3 = 0;
    }
    event->userdata3++;
    t = frames > 0 ? (float)event->userdata3 / (float)frames : 1.0f;
    t = t > 1.0f ? 1.0f : t;
    k = evtGetValue(event, event->args[6]) ? 0.5f - 0.5f * cosf(3.14159265f * t) : t;
    {
        const float x = (float)evtGetValue(event, event->args[1]), y = (float)evtGetValue(event, event->args[2]);
        const float z = (float)evtGetValue(event, event->args[3]), arc = (float)evtGetValue(event, event->args[5]);
        BtlUnit_SetPos(unit, event->userdataf[0] + (x - event->userdataf[0]) * k,
                       event->userdataf[1] + (y - event->userdataf[1]) * k + arc * 4.0f * t * (1.0f - t),
                       event->userdataf[2] + (z - event->userdataf[2]) * k);
    }
    return t >= 1.0f ? EVT_RETURN_DONE : EVT_RETURN_BLOCK;
}

/* PM64's smack command: flick the stick left again and again to fill the meter (TTYD's repeatedly-lv command on
 * letting go of the stick held left, tuned as Koops' Shell Slam's, the TTYD move with that command), for LW(9)
 * frames; AcGetOutputParam 1: how full (%) */
#define BOW_AC_FLICK                                                                                          \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(1), 25)                                                                                  \
        SET_VALUE(LW(2), 15)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(1), 24)                                                                                  \
        SET_VALUE(LW(2), 21)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(1), 22)                                                                                  \
        SET_VALUE(LW(2), 24)                                                                                  \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(1), 20)                                                                                  \
        SET_VALUE(LW(2), 25)                                                                                  \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(1), 17)                                                                                  \
        SET_VALUE(LW(2), 27)                                                                                  \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(1), 15)                                                                                  \
        SET_VALUE(LW(2), 30)                                                                                  \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(1), 12)                                                                                  \
        SET_VALUE(LW(2), 30)                                                                                  \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, 7, LW(9), 178, LW(1), LW(2), 20, 100, EVT_NULLPTR)                          \
    CALL(btlevtcmd_AcSetGaugeParam, 35, 60, 80, 100)                                                          \
    CALL(btlevtcmd_AcSetFlag, 0)                                                                              \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)

static int pm64WeaponIs(const BattleWeapon* w, const BattleWeapon* host);
/* pm64WeaponOf(weapon, host, out): out := 1 when weapon is host's slot's PM64 move (its own copy, the standalone
 * PM64 weapon, or the host's) */
static USER_FUNC(pm64WeaponOf) {
    (void)isFirstCall;
    evtSetValue(event, event->args[2],
                pm64WeaponIs((const BattleWeapon*)evtGetValue(event, event->args[0]),
                             (const BattleWeapon*)evtGetValue(event, event->args[1])));
    return EVT_RETURN_DONE;
}

/* Outta Sight. No command: she rises a little turning round (10 frames), flies over to Mario in an arc (20, 30
 * up), turns back and fades to 105 on her way down over him (Mario + (-10, 20) by his size); Mario fades to 105
 * too. Then, through the enemies' turn, every attack at him misses (TTYD's Invisible) and she can't be reached
 * (veiled). As the next turn starts, the two fade back in (by 5 a frame from 105) and she flies home; that turn
 * is hers no more (Veil's skipped turn here). Used before Mario's own act, Mario can't act this turn either.
 * sBowRest*: the event that waits for the next turn (it outlives her move). */
PORT_STATE_DATA static int sBowRestUnit = -1;
PORT_STATE_DATA static int sBowRestEvtId = -1;
PORT_STATE_DATA static int sBowRestTurn;
/* sBowHidden: Mario under her veil now; sBowOwnInvisible: his own Invisible turns from before (a Boo's Sheet), kept
 * when she lets him out; sBowHp: his HP as he went under (tests: nothing at him may land); sBowOutPending: Mario's
 * side waits for her to bring him out as the next turn starts (portPm64BowOutWait) */
PORT_STATE_DATA static int sBowHidden;
PORT_STATE_DATA static int sBowOwnInvisible;
PORT_STATE_DATA static int sBowHp;
PORT_STATE_DATA static int sBowOutPending;
PORT_STATE_DATA static int sBowOutWaited;

int portPm64DrawVeiled(const void* u) {
    const BattleUnit* unit = (const BattleUnit*)u;
    return unit != NULL && unit->currentKind == UNIT_VIVIAN && portPm64PartnerOn(6) == PM64_PARTNER_BOW;
}

/* pm64BowHide(on): Mario hidden (Invisible until the next turn starts) or out again; on 1 also ends Mario's
 * turn when he hasn't acted yet (in PM64 he can't act while Outta Sight is up) */
static USER_FUNC(pm64BowHide) {
    BattleWork* wp = _battleWorkPointer;
    BattleUnit* mario = wp != NULL ? BattleGetMarioPtr(wp) : NULL;
    const int on = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (mario == NULL) {
        return EVT_RETURN_DONE;
    }
    if (on) {
        if (!sBowHidden) {
            sBowOwnInvisible = BtlUnit_CheckStatus(mario, STATUS_INVISIBLE) ? mario->invisibleTurns : 0;
            sBowHp = mario->currentHp;
            {
                /* tests: TTYD_PM64_OUTTA_STATUS=<status>[,<status>...] those statuses (StatusEffectType numbers: 6
                   Electric, 16 Charge, 7 Dodgy...) put on Mario as he goes under, 3 turns each: Outta Sight with
                   other statuses on him */
                const char* v = getenv("TTYD_PM64_OUTTA_STATUS");
                while (v != NULL && *v != '\0') {
                    char* end;
                    const long st = strtol(v, &end, 10);
                    if (end == v) {
                        break;
                    }
                    if (st > 0 && st < STATUS_FRIGHT && st != STATUS_INVISIBLE && st != STATUS_FLIPPED) {
                        BtlUnit_SetStatus(mario, (StatusEffectType)st, 3, 3);
                        if (pm64Log()) {
                            printf("[pm64] Bow: test status %ld on Mario as he goes under\n", st);
                            fflush(stdout);
                        }
                    }
                    v = *end == ',' ? end + 1 : end;
                }
            }
        }
        sBowHidden = 1;
        sBowOutPending = 1;
        sBowOutWaited = 0;
        BtlUnit_SetStatus(mario, STATUS_INVISIBLE, 99, 0);
        if (mario->movesRemaining > 0) {
            mario->movesRemaining = 0;
            if (pm64Log()) {
                printf("[pm64] Bow: Outta Sight before Mario's act: his turn is over\n");
                fflush(stdout);
            }
        }
        sBowRestUnit = BattleTransID(event, BTL_UNIT_SELF);
        sBowRestTurn = wp->turnCount;
        if (pm64Log()) {
            printf("[pm64] Bow: Outta Sight on (turn %d: Mario invisible, Bow veiled)\n", (int)wp->turnCount);
            fflush(stdout);
        }
    } else if (sBowHidden) {
        /* out again: his own Invisible (a Boo's Sheet before she hid him) left as it was, else none */
        sBowHidden = 0;
        BtlUnit_SetStatus(mario, STATUS_INVISIBLE, sBowOwnInvisible, 0);
        if (pm64Log()) {
            printf("[pm64] Bow: Mario out of Outta Sight (HP %d -> %d while hidden%s)\n", sBowHp, (int)mario->currentHp,
                   sBowOwnInvisible > 0 ? ", his own Invisible kept" : "");
            fflush(stdout);
        }
    }
    return EVT_RETURN_DONE;
}

/* pm64BowOutDone: she is home; Mario's side may act (her turn stays used) */
static USER_FUNC(pm64BowOutDone) {
    (void)event;
    (void)isFirstCall;
    if (sBowOutPending && pm64Log()) {
        printf("[pm64] Bow: home again, Mario's side may act (%s)\n",
               sBowOutWaited ? "the menu waited for her" : "nothing was waiting");
        fflush(stdout);
    }
    sBowOutPending = 0;
    return EVT_RETURN_DONE;
}

/* pm64MarioCrouch(on): in Paper Mario he crouches under her (unless he can't move) and stands up again once she
 * is home. TTYD's closest pose is the crouch before a spring (M_P_1, holding its crouched last frame: the field's
 * Outta Sight uses it too); off: his stay pose from the table again, only if it was put on here. */
PORT_STATE_DATA static int sMarioCrouched;

/* out of battle (pm64MovesFrame): Outta Sight's record of Mario let go. A battle that ended with him under her veil
 * (the last foe gone on its own turn) left it set, and the next battle's Outta Sight then skipped noting his own
 * Invisible turns and gave him the stale count back as she let him out. */
static void bowBattleOver(void) {
    sBowHidden = 0;
    sBowOwnInvisible = 0;
    sBowOutPending = 0;
    sMarioCrouched = 0;
}

static USER_FUNC(pm64MarioCrouch) {
    BattleWork* wp = _battleWorkPointer;
    BattleUnit* mario = wp != NULL ? BattleGetMarioPtr(wp) : NULL;
    BattleUnitPart* part;
    const int on = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (mario == NULL || (part = BtlUnit_GetPartsPtr(mario, BtlUnit_GetBodyPartsId(mario))) == NULL) {
        sMarioCrouched = 0;
        return EVT_RETURN_DONE;
    }
    if (on) {
        if (BtlUnit_CheckStatus(mario, STATUS_SLEEP) || BtlUnit_CheckStatus(mario, STATUS_STOP) ||
            BtlUnit_CheckStatus(mario, STATUS_FREEZE) || BtlUnit_CheckStatus(mario, STATUS_INSTANT_KILL) ||
            mario->currentHp <= 0) {
            return EVT_RETURN_DONE; /* (PM64: an immobile Mario keeps his own pose) */
        }
        if (part->color.a == 0xFF) {
            part->color.a = 0xFE; /* (a pose put on at full alpha draws solid through the fade that follows) */
        }
        BtlUnit_SetAnim(part, "M_P_1");
        sMarioCrouched = 1;
        if (pm64Log()) {
            printf("[pm64] Bow: Mario crouches under her (M_P_1)\n");
            fflush(stdout);
        }
    } else if (sMarioCrouched) {
        sMarioCrouched = 0;
        BtlUnit_SetAnimType(part, BTL_POSE_STAY);
        if (pm64Log()) {
            printf("[pm64] Bow: Mario stands again\n");
            fflush(stdout);
        }
    }
    return EVT_RETURN_DONE;
}

/* Outta Sight cut short as Mario fades under her, before he is hidden: he stands again, solid */
static void bowMarioStands(void) {
    BattleUnit* mario = _battleWorkPointer != NULL ? BattleGetMarioPtr(_battleWorkPointer) : NULL;
    BattleUnitPart* part;
    if (!sMarioCrouched || sBowHidden || mario == NULL ||
        (part = BtlUnit_GetPartsPtr(mario, BtlUnit_GetBodyPartsId(mario))) == NULL) {
        return;
    }
    sMarioCrouched = 0;
    part->color.a = 255;
    BtlUnit_SetAnimType(part, BTL_POSE_STAY);
}

int portPm64BowOutWait(int phase) {
    BattleWork* wp = _battleWorkPointer;
    static int sFrames;
    if (!sBowOutPending) {
        sFrames = 0;
        return 0;
    }
    if (gp == NULL || !gp->inBattle || wp == NULL || sBowRestEvtId < 0 || !evtCheckID(sBowRestEvtId)) {
        sBowOutPending = 0; /* (her watch is gone: nothing to wait for) */
        return 0;
    }
    if (wp->turnCount == sBowRestTurn || phase == BATTLE_PHASE_ENEMY || phase == BATTLE_PHASE_AFTER_ENEMY) {
        return 0; /* (the turn she hid him in: the enemies' turn goes on with him hidden) */
    }
    if (++sFrames > 600) {
        sBowOutPending = 0; /* (never hold a battle up: 10 s at most) */
        if (pm64Log()) {
            printf("[pm64] Bow: Outta Sight's wait gave up\n");
            fflush(stdout);
        }
        return 0;
    }
    if (!sBowOutWaited && pm64Log()) {
        printf("[pm64] Bow: Mario's side waits for Outta Sight to end (turn %d)\n", (int)wp->turnCount);
        fflush(stdout);
    }
    sBowOutWaited = 1;
    return 1;
}

/* pm64BowRestWait(stage, out ok, out unit): stage 0 blocks until the next turn starts, stage 1 until her
 * skipped turn has passed; ok 0 when the battle or she is gone first */
static USER_FUNC(pm64BowRestWait) {
    BattleWork* wp = _battleWorkPointer;
    const BattleUnit* unit;
    const int stage = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (gp == NULL || !gp->inBattle || wp == NULL || sBowRestUnit < 0 ||
        (unit = BattleGetUnitPtr(wp, sBowRestUnit)) == NULL || unit->currentKind != UNIT_VIVIAN ||
        !(unit->attributeFlags & UNIT_ATTR_VEILED)) {
        if (pm64Log()) {
            printf("[pm64] Bow: Outta Sight's rest ended early (battle over or she left)\n");
            fflush(stdout);
        }
        evtSetValue(event, event->args[1], 0);
        sBowRestEvtId = -1;
        sBowOutPending = 0;
        return EVT_RETURN_DONE;
    }
    if (stage == 0 ? wp->turnCount == sBowRestTurn : unit->work[UW_VIVIAN_VEIL_TURNS] >= 2) {
        return EVT_RETURN_BLOCK;
    }
    if (pm64Log()) {
        printf(stage == 0 ? "[pm64] Bow: Outta Sight over (turn %d starts): back out\n"
                          : "[pm64] Bow: her turn skipped (turn %d)\n",
               (int)wp->turnCount);
        fflush(stdout);
    }
    evtSetValue(event, event->args[1], 1);
    evtSetValue(event, event->args[2], sBowRestUnit);
    if (stage == 1) {
        sBowRestEvtId = -1;
    }
    return EVT_RETURN_DONE;
}

static USER_FUNC(pm64BowRestStart);
#include "bow_moves.inc" /* her four scripts */

/* pm64BowRestStart: the rest's watch, an event of its own (one at a time) */
static USER_FUNC(pm64BowRestStart) {
    EventEntry* e;
    int i;
    (void)isFirstCall;
    if (sBowRestEvtId < 0 || !evtCheckID(sBowRestEvtId)) {
        e = evtEntry(sBowRestEvt, 10, 0);
        sBowRestEvtId = e != NULL ? e->eventId : -1;
    }
    /* (her row over Mario, 2, outlives the move: the rest's from now, dropped if it ends early) */
    i = forcedSlot(evtUnit(event, BTL_UNIT_SELF), 0);
    if (i >= 0 && sBowRestEvtId >= 0) {
        sForced[i].owner = sBowRestEvtId;
    }
    return EVT_RETURN_DONE;
}

/* tests: TTYD_PM64_LOG=1 (as pm64_field_pc.c's) */
static int pm64Log(void) {
    static int sOn = -1;
    if (sOn < 0) {
        const char* v = getenv("TTYD_PM64_LOG");
        sOn = v != NULL && v[0] != '\0' && v[0] != '0';
    }
    return sOn;
}

typedef struct {
    int p;
    BattleWeapon* weapon;
    int move;
    signed char dmg[6];
    unsigned short fx;
    BattleWeapon* base; /* another host move whose script, targets and damage it takes (NULL: its own) */
    unsigned char buff; /* BUFF_*: the port's helping script instead */
    const EvtWord* script; /* the port's own script for it (PM64's choreography), NULL the host's */
    const BattleWeapon* help; /* the TTYD move whose action-command help text fits the script's command */
    unsigned char targets;    /* TARGETS_*: the script's targets, over the weapon's */
    char kept;
    BattleWeapon own;       /* the host's weapon as the game has it */
    BattleWeapon baseOwn;   /* base's, as the game has it */
    BattleWeapon ownWeapon; /* standalone PM64 weapon (never writes host's) */
    char nameKey[24];
    char descKey[24];
} MoveMap;

static MoveMap sMoves[] = {
    /* Headbonk: Headbonk's weapon, the port's leap and bounce (PM64's 1 / 2 / 3 a hit by rank, two hits in time) */
    {PM64_PARTNER_GOOMBARIO, &partyWeapon_ChristineNormalAttack, 0, {1, 1, 2, 2, 3, 3}, FX_JUMP, NULL, BUFF_NONE, sHeadbonkEvt,
     &partyWeapon_ChristineNormalAttack, 0},
    /* Tattle: Tattle's weapon, the port's (PM64's: no action command) */
    {PM64_PARTNER_GOOMBARIO, &partyWeapon_ChristineMonosiri, 1, {0}, 0, NULL, BUFF_NONE, sTattleEvt, &sGoombarioNoHelp, 0},
    /* Multibonk: Multibonk's weapon, the port's bounces (PM64's 3 each) */
    {PM64_PARTNER_GOOMBARIO, &partyWeapon_ChristineRenzokuAttack, 3, {3, 3, 3, 3, 3, 3}, FX_JUMP, NULL, BUFF_NONE,
     sMultibonkEvt, &partyWeapon_ChristineRenzokuAttack, 0},
    {PM64_PARTNER_GOOMBARIO, &partyWeapon_ChristineKiss, 2, {0}, 0, NULL, BUFF_CHARGE_SELF}, /* Charge: Rally Wink */
    /* Shell Toss: Shell Toss's weapon and hold-left command, the port's toss (PM64's damage by rank) */
    {PM64_PARTNER_KOOPER, &partyWeapon_NokotarouKouraAttack, 0, {1, 2, 2, 3, 3, 5}, 0, NULL, BUFF_NONE, sShellTossEvt,
     &partyWeapon_NokotarouKouraAttack, 0},
    /* Power Shell: Power Shell's weapon (every enemy on the ground), Shell Toss's command (PM64's same hammer one) */
    {PM64_PARTNER_KOOPER, &partyWeapon_NokotarouSyubibinKoura, 1, {1, 2, 1, 3, 1, 4}, 0, NULL, BUFF_NONE,
     sPowerShellEvt, &partyWeapon_NokotarouKouraAttack, 0},
    /* Dizzy Shell: Shell Shield's slot on Shell Slam's targets (the enemies on the ground), no damage, the port's
       spin (the meter's dizzy chance: kooperDizzyWeapon) */
    {PM64_PARTNER_KOOPER, &partyWeapon_NokotarouKouraGuard, 2, {0}, FX_DIZZY, &partyWeapon_NokotarouTsuranukiKoura,
     BUFF_NONE, sDizzyShellEvt, &partyWeapon_SandersSuperBombAttack, 0},
    /* Fire Shell: Shell Slam's weapon, the port's (the meter's damage: kooperFireDamage); PM64's push-left meter,
       Shell Slam's tilt-left input and text */
    {PM64_PARTNER_KOOPER, &partyWeapon_NokotarouTsuranukiKoura, 3, {1, 6, 1, 6, 1, 6}, FX_FIRE, NULL, BUFF_NONE,
     sFireShellEvt, &sPm64HelpMashLeft, 0},
    /* (Bobbery's free Bomb as Bombette's free Body Slam, not her 3 FP Bomb: she had no free move) */
    /* Body Slam: Bomb's weapon, the port's ram (PM64's damage by rank) */
    {PM64_PARTNER_BOMBETTE, &partyWeapon_SandersNormalAttack, 0, {1, 2, 2, 3, 3, 5}, FX_CONTACT, NULL, BUFF_NONE, sBodySlamEvt},
    /* Bomb: Bomb Squad's slot on Bobbery's Bomb's targets (one enemy), the port's run and blast (the meter's
       damage: pm64BombDamage) */
    {PM64_PARTNER_BOMBETTE, &partyWeapon_SandersTimeBombSet, 1, {1, 5, 1, 6, 1, 7}, FX_BLAST | FX_NO_CONTACT, &partyWeapon_SandersNormalAttack,
     BUFF_NONE, sBombEvt, &partyWeapon_SandersSuperBombAttack, 0},
    /* Power Bomb: Hold Fast's slot on Bob-ombast's targets (the enemies on the ground), the port's */
    {PM64_PARTNER_BOMBETTE, &partyWeapon_SandersCounterSet, 2, {1, 6, 1, 6, 1, 7}, FX_GROUND | FX_BLAST | FX_NO_CONTACT,
     &partyWeapon_SandersSuperBombAttack, BUFF_NONE, sPowerBombEvt, &partyWeapon_SandersSuperBombAttack, 0},
    /* Mega Bomb: Bob-ombast's, the port's */
    {PM64_PARTNER_BOMBETTE, &partyWeapon_SandersSuperBombAttack, 3, {1, 7, 1, 7, 1, 7}, FX_BLAST | FX_NO_CONTACT, NULL, BUFF_NONE, sMegaBombEvt, &partyWeapon_SandersSuperBombAttack, 0},
    /* Sky Dive: Ground Pound's weapon, the port's swoop onto one enemy (PM64's damage by rank) */
    {PM64_PARTNER_PARAKARRY, &partyWeapon_YoshiNormalAttack, 0, {1, 2, 2, 3, 4, 5}, 0, NULL, BUFF_NONE, sSkyDiveEvt, &partyWeapon_ChristineNormalAttack, 0},
    /* Air Lift: Gulp's slot on Gale Force's weapon at one enemy (no damage; carried off), the port's lift */
    {PM64_PARTNER_PARAKARRY, &partyWeapon_YoshiNomikomi_Shot, 2, {0}, FX_SINGLE, &partyWeapon_ClaudaBreathAttack,
     BUFF_NONE, sAirLiftEvt, &partyWeapon_SandersSuperBombAttack, 0},
    /* Shell Shot: Mini-Egg's weapon, the port's winged shell into one enemy */
    {PM64_PARTNER_PARAKARRY, &partyWeapon_YoshiEggAttack_Minimini, 1, {0, 5, 0, 6, 0, 7}, 0, NULL, BUFF_NONE, sShellShotEvt, &partyWeapon_NokotarouKouraAttack, TARGETS_ANY_ONE},
    /* Air Raid: Stampede's weapon, the port's zoom over every enemy; PM64's push-left meter, Shell Slam's tilt-left
       input and text */
    {PM64_PARTNER_PARAKARRY, &partyWeapon_YoshiCallGuard, 3, {2, 6, 2, 6, 2, 6}, FX_NO_CONTACT, NULL, BUFF_NONE, sAirRaidEvt, &sPm64HelpMashLeft, TARGETS_ALL},
    /* Lakilester on Flurrie (her four slots, the ranks they open at as Yoshi's were: Body Slam and Gale Force
       first, Lip Lock at Super, Dodgy Fog at Ultra) */
    /* Spiny Flip: Body Slam's slot on Ground Pound's weapon (one enemy, a throw: no contact), the port's aimed throw
       from where he floats (PM64's damage by rank, only on a hit aim); Body Slam's sight */
    {PM64_PARTNER_LAKILESTER, &partyWeapon_ClaudaNormalAttack, 0, {0, 3, 0, 4, 0, 5}, FX_NO_CONTACT, &partyWeapon_YoshiNormalAttack,
     BUFF_NONE, sSpinyFlipEvt, &partyWeapon_ClaudaNormalAttack, TARGETS_NO_CEILING},
    /* Hurricane: Gale Force's weapon (no damage; blown away), the port's breath; Smooch's A-and-B gauge */
    {PM64_PARTNER_LAKILESTER, &partyWeapon_ClaudaBreathAttack, 3, {0}, FX_NO_CONTACT, NULL, BUFF_NONE, sHurricaneEvt,
     &partyWeapon_ChuchurinaKiss, 0},
    /* Spiny Surge: Lip Lock's slot on Mini-Egg's weapon (thrown: no contact, nothing drained), the port's tosses then
       every enemy (the meter's damage by rank: lakilesterSurgeDamage); Shell Slam's let-go-of-left gauge */
    {PM64_PARTNER_LAKILESTER, &partyWeapon_ClaudaPredationAttack, 1, {1, 2, 2, 3, 3, 4}, FX_NO_CONTACT,
     &partyWeapon_YoshiEggAttack_Minimini, BUFF_NONE, sSpinySurgeEvt, &partyWeapon_NokotarouTsuranukiKoura, TARGETS_ALL},
    /* Cloud Nine: Dodgy Fog's slot, Mario Dodgy for PM64's turns (1 plus the lights caught); the port's ride, PM64's
       three-chances command as Mini-Egg's three lights and text */
    {PM64_PARTNER_LAKILESTER, &partyWeapon_ClaudaKumogakureAttack, 2, {0}, 0, NULL, BUFF_DODGY_MARIO, sCloudNineEvt,
     &sPm64HelpLights, 0},
    /* Electro Dash: Love Slap's weapons, PM64's dash and charge on a hold-A command (one hit) */
    {PM64_PARTNER_WATT, &partyWeapon_ChuchurinaNormalAttackLeft, 0, {1, 3, 1, 4, 1, 5}, FX_SHOCK, NULL, BUFF_NONE, sElectroDashEvt, &sWattHelpHoldA, 0},
    {PM64_PARTNER_WATT, &partyWeapon_ChuchurinaNormalAttackRight, 0, {1, 3, 1, 4, 1, 5}, FX_SHOCK, NULL, BUFF_NONE, sElectroDashEvt, &sWattHelpHoldA, 0},
    {PM64_PARTNER_WATT, &partyWeapon_ChuchurinaNormalAttackLeftLast, 0, {1, 3, 1, 4, 1, 5}, FX_SHOCK, NULL, BUFF_NONE,
     sElectroDashEvt, &sWattHelpHoldA, 0},
    {PM64_PARTNER_WATT, &partyWeapon_ChuchurinaNormalAttackRightLast, 0, {1, 3, 1, 4, 1, 5}, FX_SHOCK, NULL, BUFF_NONE,
     sElectroDashEvt, &sWattHelpHoldA, 0},
    /* Power Shock: Kiss Thief on Tease's weapon, at one enemy; Mega Shock: Tease, at all; PM64's charge and
       discharge on a mash gauge, its fill the paralysis chance (Power Shock's mashes A, as PM64's; Mega Shock's
       A and B by turns, Smooch's, for PM64's A and B together) */
    {PM64_PARTNER_WATT, &partyWeapon_ChuchurinaItemSteal, 1, {0}, FX_SHOCK | FX_PARALYZE | FX_SINGLE | FX_NO_CONTACT,
     &partyWeapon_ChuchurinaMadowaseAttack, BUFF_NONE, sPowerShockEvt, &sWattHelpMash, 0},
    {PM64_PARTNER_WATT, &partyWeapon_ChuchurinaMadowaseAttack, 3, {0}, FX_SHOCK | FX_PARALYZE | FX_NO_CONTACT, NULL, BUFF_NONE, sMegaShockEvt,
     &sPm64HelpAB, 0},
    /* Turbo Charge: Smooch, at Mario; PM64's whirl round him on a three-lights command, attack +1 for PM64's turns (1
       plus the lights caught) */
    {PM64_PARTNER_WATT, &partyWeapon_ChuchurinaKiss, 2, {0}, 0, NULL, BUFF_ATK_MARIO, sTurboChargeEvt, &sPm64HelpLights, 0},
    /* Belly Flop: Shade Fist's weapon, the port's leap and flop */
    {PM64_PARTNER_SUSHIE, &partyWeapon_VivianNormalAttack, 0, {1, 3, 2, 4, 3, 5}, FX_JUMP, NULL, BUFF_NONE, sBellyFlopEvt, &partyWeapon_NokotarouKouraAttack, 0},
    /* Squirt: Infatuate's slot on Shade Fist's weapon (one enemy), the port's jet of water; PM64's hold-and-tap
     * meter on Tease's gauge and text, its bands' damage (3 up to 5 / 6 / 7 by rank: sushieSquirtDamage) */
    {PM64_PARTNER_SUSHIE, &partyWeapon_VivianCharmKissAttack, 1, {3, 5, 3, 6, 3, 7}, FX_WATER | FX_NO_CONTACT, &partyWeapon_VivianNormalAttack, BUFF_NONE,
     sSquirtEvt, &sPm64HelpFill, 0},
    /* Water Block: Veil's slot, the defense-up buff on Mario for PM64's turns (1 plus the lights caught), the port's
       script; PM64's three-chances command as Mini-Egg's three lights and its text ("Press A when (light) lights
       up!"). Once Mario's jump's timed A on Hold Fast's text, which named a light that never showed (playtest) */
    {PM64_PARTNER_SUSHIE, &partyWeapon_VivianShadowGuard, 2, {0}, 0, NULL, BUFF_DEF_MARIO, sWaterBlockEvt,
     &sPm64HelpLights, 0},
    /* Tidal Wave: Fiery Jinx's weapon and command, the port's wave; damage the buttons pressed (the script's
     * pm64GaugeDamage; PM64's goes by the meter's quality) */
    {PM64_PARTNER_SUSHIE, &partyWeapon_VivianMagicalPowder, 3, {1, 1, 1, 1, 1, 1}, FX_WATER | FX_NO_CONTACT, NULL, BUFF_NONE, sTidalWaveEvt},
    /* Bow's (wearBow): Smack on Shade Fist (1 a slap at every rank: PM64's Smack 1-3), Outta Sight on Veil,
       Spook on Fiery Jinx, Fan Smack on Infatuate, on Shade Fist's weapon (one enemy; 2 a slap) */
    {PM64_PARTNER_BOW, &partyWeapon_VivianNormalAttack, 0, {1, 1, 1, 1, 1, 1}, FX_CONTACT, NULL, BUFF_NONE, sSmackEvt},
    {PM64_PARTNER_BOW, &partyWeapon_VivianShadowGuard, 1, {0}, 0, NULL, BUFF_NONE, sOuttaSightEvt},
    {PM64_PARTNER_BOW, &partyWeapon_VivianMagicalPowder, 2, {0}, 0, NULL, BUFF_NONE, sSpookEvt},
    {PM64_PARTNER_BOW, &partyWeapon_VivianCharmKissAttack, 3, {2, 2, 2, 2, 2, 2}, 0, &partyWeapon_VivianNormalAttack,
     BUFF_NONE, sSmackEvt},
};
#define MOVES (int)(sizeof(sMoves) / sizeof(sMoves[0]))

/* whether w is the PM64 move in host weapon's slot: the host's weapon itself, or a move's own copy of it
 * (ownWeapon: a battle's weapon is the copy, never the host's) */
static int pm64WeaponIs(const BattleWeapon* w, const BattleWeapon* host) {
    int i;
    if (w == NULL || host == NULL) {
        return 0;
    }
    if (w == host) {
        return 1;
    }
    for (i = 0; i < MOVES; i++) {
        if (&sMoves[i].ownWeapon == w) {
            return sMoves[i].weapon == host;
        }
    }
    return 0;
}

/* the rank (0-2) of the PM64 partner whose move weapon w is now */
static int weaponRank(const BattleWeapon* w) {
    int i;
    for (i = 0; i < MOVES; i++) {
        if (&sMoves[i].ownWeapon == w ||
            (sMoves[i].weapon == w && portPm64PartnerOn(kWho[sMoves[i].p].host) == sMoves[i].p)) {
            return portMemberRank(portMemberOfPm64(sMoves[i].p));
        }
    }
    return 0;
}
