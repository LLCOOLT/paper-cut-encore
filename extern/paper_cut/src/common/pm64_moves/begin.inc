/* Paper Mario 64's partners' battle moves, first part: what a move's row says (scripts.inc's sMoves) and the scripts' first
 * building blocks: the row a unit plays, the effects, the beam, the dark behind the stage. Included by each game's own file of
 * the partners (port/src/common/pm64_partner_pc.c), which has sForced, the host moves' weapons (partyWeapon_*) and draws the dark. */
/* PM64's battles run at 30 frames a second, TTYD's at 60: a PM64 script's numbers are made TTYD's with these, so
 * the moves play at PM64's real speed (and move every TTYD frame, smoothly). Frames (waits, move / jump / effect
 * times, loop counts of a per-frame loop) twice; a distance or angle per frame half; an acceleration
 * (per frame per frame) a quarter. The shared building blocks (PM64_HOME, PM64_BOUNCE, sHitAllEvt's
 * LW(11), pm64Throw, pm64Beam, pm64Fx's lifetimes) take PM64's numbers and do it themselves. An
 * effect's duration from a PM64 script is a PM64 frame count too (PM64_FRAMES); only TTYD's own effects' and
 * commands' numbers, already TTYD frames, stay as they are. */
/* What a move remembers between frames is marked with this: save states and rewind bring it back. */
#ifndef PORT_STATE_DATA
#define PORT_STATE_DATA /* (this game keeps no such section) */
#endif

#define PM64_FRAMES(n) ((n) * 2)
#define PM64_SPEED(v) FLOAT((v) * 0.5f)
#define PM64_ACCEL(a) FLOAT((a) * 0.25f)
#define PM64_PER_FRAME(v) ((v) * 0.5f) /* (in C: a per-frame step) */

/* a host's move and the PM64 move (0..3 of the partner's four) it stands for,
 * and what of PM64's it takes beyond the name, text and FP cost:
 *   dmg: PM64's damage by rank (Normal, Super, Ultra) without and with the
 *        action command done well, where the host's weapon goes by the same
 *        six numbers (weaponGetPowerFromPartyAttackLv); {0} keeps the host's.
 *        PM64's own numbers.
 *   fx: the move's other effects, mapped onto TTYD's (FX_*). */
enum {
    FX_NONE = 0,
    FX_SHOCK = 1,    /* electric, through defense (Electro Dash) */
    FX_WATER = 2,    /* water: no fire, no burn (TTYD has no water element: normal) */
    FX_PARALYZE = 4, /* paralysis as TTYD's stop, 3 turns, at the action command's chance (Mega Shock) */
    FX_SINGLE = 8,   /* one enemy, not all (Power Shock on Tease's script) */
    FX_FIRE = 16,    /* fire; PM64 has no burn (Fire Shell) */
    FX_DIZZY = 32,   /* no damage: dizzy, 2 turns (Dizzy Shell) */
    FX_GROUND = 64,  /* enemies on the ground only (Power Bomb) */
    FX_CONTACT = 128, /* a plain ram (Body Slam: PM64's damage type 0, ignoring a spiky top only): normal
                         element, so no blast look, no grounding or flipping; other hazards hurt her */
    FX_JUMP = 256,    /* a jump on the enemy (Headbonk, Multibonk, Belly Flop): flips a shelled enemy, grounds a
                         winged one, as a stomp */
    FX_BLAST = 512,   /* an explosion (Bombette's bombs): TTYD's explosion element, flips what a bomb flips */
    FX_NO_CONTACT = 1024, /* it never touches the enemy (a jet, a wave, a thrown spiny, a blast): no counter hurts
                             the partner, as TTYD's own ranged moves (Fiery Jinx, Mini-Egg, Gale Force:
                             COUNTER_RESIST_ALL), whatever the borrowed weapon's contact flags */
};

/* the moves that help rather than hit: the port's own script (sBuffEvt), the
 * status on the one it targets */
enum {
    BUFF_NONE,
    BUFF_CHARGE_SELF, /* Goombario's Charge: TTYD's Charge on himself, +2 (+3 at Ultra rank) */
    BUFF_ATK_MARIO,   /* Watt's Turbo Charge: Mario's attack +1 for 3 turns */
    BUFF_DODGY_MARIO, /* Lakilester's Cloud Nine: Mario dodgy (TTYD's 50% evasion) for 3 turns */
    BUFF_DEF_MARIO,   /* Sushie's Water Block: Mario's defense +1 for 3 turns */
};

/* a move row's targets over its weapon's (MoveMap.targets) */
enum {
    TARGETS_WEAPON,     /* as the weapon has them */
    TARGETS_ALL,        /* every enemy it can reach */
    TARGETS_ANY_ONE,    /* any one enemy: in the air or on the ceiling too */
    TARGETS_NO_CEILING, /* not one on the ceiling */
};

/* args[0] := the unit running the script's glad pose (its host model's Y_1: drawn as the PM64 sprite's glad
 * animation) */
static USER_FUNC(pm64GladPose) {
    /* (the hosts of the buff moves: Goombella, Yoshi, Flurrie, Ms. Mowz) */
    const BattleUnit* unit = BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, BTL_UNIT_SELF));
    const char* name = "PKR_Y_1";
    if (unit != NULL && unit->currentKind == UNIT_YOSHI) {
        name = "PYS_Y_1";
    } else if (unit != NULL && unit->currentKind == UNIT_FLURRIE) {
        name = "PWD_Y_1";
    } else if (unit != NULL && unit->currentKind == UNIT_MS_MOWZ) {
        name = "PCH_Y_1";
    }
    evtSetValue(event, event->args[0], (EvtWord)name);
    return EVT_RETURN_DONE;
}

/* The buff moves: the partner turns to the one it helps, cheers (the PM64
 * sprite's glad animation), and the status lands; then back to standing. */
static EVT_BEGIN(sBuffEvt)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, LW(3))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    CALL(btlevtcmd_GetUnitId, BTL_UNIT_SELF, LW(0))
    IF_INT_NOT_EQUAL(LW(0), LW(3))
        CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
        CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    END_IF
    CALL(pm64GladPose, LW(0))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, LW(0))
    WAIT_FRAMES(30)
    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
    WAIT_FRAMES(45)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_STAY)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* --- the port's own battle scripts: PM64's choreography with TTYD's commands and damage */

static BattleUnit* evtUnit(EventEntry* event, EvtWord arg) {
    return BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, evtGetValue(event, arg)));
}

/* The event a move's leftovers (a forced row, a held effect, held damage) belong to: the unit's attack while
 * it runs (a move's children and siblings with it), else the event at the top of the caller's chain (Outta
 * Sight's rest). A counter, a superguard or a torn-down battle can end that event before the move's own
 * PM64_END undoes them: pm64MovesFrame then drops whatever is left of an event that is gone. */
static int pm64Owner(EventEntry* event, const BattleUnit* unit) {
    int n;
    if (unit != NULL && unit->attackEventId != 0 && evtCheckID(unit->attackEventId)) {
        return unit->attackEventId;
    }
    for (n = 0; event != NULL && n < 64; n++) {
        if (event->waitingEvent != NULL) {
            event = event->waitingEvent;
        } else if (event->brotherEvent != NULL) {
            event = event->brotherEvent;
        } else {
            break;
        }
    }
    return event != NULL ? event->eventId : 0;
}

static int forcedSlot(const BattleUnit* unit, int make) {
    int i, free = -1;
    if (unit == NULL) {
        return -1;
    }
    for (i = 0; i < (int)(sizeof(sForced) / sizeof(sForced[0])); i++) {
        if (sForced[i].unit == unit) {
            return i;
        }
        if (free < 0 && (sForced[i].unit == NULL || sForced[i].anim < 0)) {
            free = i;
        }
    }
    if (make && free >= 0) {
        sForced[free].unit = unit;
        sForced[free].ox = sForced[free].oy = sForced[free].oz = 0.0f;
    }
    return make ? free : -1;
}

/* pm64SetAnim(unit, anim, overlay): the unit's PM64 sprite plays battle row anim (-1: back to its host
 * pose's), with row overlay drawn over it (-1 none) */
static USER_FUNC(pm64SetAnim) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    const int anim = evtGetValue(event, event->args[1]), over = evtGetValue(event, event->args[2]);
    const int i = forcedSlot(unit, anim >= 0);
    if (i >= 0) {
        sForced[i].anim = (signed char)anim;
        sForced[i].overlay = (signed char)over;
        sForced[i].ox = sForced[i].oy = sForced[i].oz = 0.0f;
        sForced[i].owner = pm64Owner(event, unit);
        if (anim < 0) {
            sForced[i].unit = NULL;
        }
    } else if (anim >= 0 && unit != NULL && pm64Log()) {
        printf("[pm64] no free slot: row %d not shown\n", anim); /* (tests: never, now that leftovers go) */
        fflush(stdout);
    }
    return EVT_RETURN_DONE;
}

/* the PM64 battle row a move has unit's sprite on (pm64SetAnim), -1 none: the host pose's own (tests: the move sweep's
 * check that a move leaves none) */
int portPm64UnitRow(const BattleUnit* unit) {
    const int i = forcedSlot(unit, 0);
    return i >= 0 ? sForced[i].anim : -1;
}

static void forcedClear(int i) {
    sForced[i].unit = NULL;
    sForced[i].anim = sForced[i].overlay = -1;
    sForced[i].ox = sForced[i].oy = sForced[i].oz = 0.0f;
    sForced[i].owner = 0;
}

/* pm64Fx(kind, unit, height): an effect on the unit, height units up (the game's own PM64 effects, eff/n64):
 *   0 the held ones end            1 the charge sparkles          2 electricity (held)
 *   3 a cloud puff                 4 a splash                     5 Watt's charge glow (held)
 *   6 a shock flash                7 a lightning strike           8 a block of water (Water Block)
 *   9 a whirlwind                  10 a flame                     11 dizzy stars
 *   12 a curtain of water          13 water spray                 14 Watt's flash
 *   15, 16, 17 Bombette's blast (small, big, huge)                18 confetti (Fan Smack)
 *   19 a lens flare (Air Raid)            20 energy gathering in (for
 *   Spook)                                                        21 a shockwave of light (Mega Shock's)
 *   22 sparkles (40 across: Air Raid's; eff/n64 stardust) */
enum { HELD_SPARK, HELD_GLOW, HELD_COUNT };

/* The TTYD stand-in under PM64's water sounds ("SOUND_X|" PM64_WATER_SFX: heard when no ROM's sounds play). Not
 * SFX_BTL_STAGE_FALL_WATER1: that one loops (eff_fall.c keeps it and stops it), and started on its own it never
 * stopped: Water Block's water played on through the battle (0.6.0 playtest). tools/port/pm64_sfx_lint.py checks
 * the moves for looping stand-ins left on. */
#define PM64_WATER_SFX "SFX_MARIO_FALL_WATER1"
static struct {
    EffectEntry* e;
    void* work;       /* (its userdata and type when made: a pool entry another effect has taken since is left be) */
    const char* type;
    u32 inBattle;     /* (and whether a battle's or the field's) */
    int owner;        /* (pm64Owner) */
} sHeld[HELD_COUNT];

/* still the effect made then (shockFrame's test) */
static int effStillOurs(EffectEntry* e, void* work, const char* type) {
    return e != NULL && e->flags != 0 && e->userdata == work && e->type != NULL && type != NULL &&
           strcmp(e->type, type) == 0;
}

/* held effect i is still the one made then, and not already asked to go */
static int heldOurs(int i) {
    return effStillOurs(sHeld[i].e, sHeld[i].work, sHeld[i].type) && sHeld[i].e->inBattle == sHeld[i].inBattle &&
           !(sHeld[i].e->flags & EFFECT_FLAG_DELETE_REQUESTED);
}

/* held effect i let go of without touching it (it ended, or its entry is another's) */
static void heldForget(int i) {
    sHeld[i].e = NULL;
    sHeld[i].work = NULL;
    sHeld[i].type = NULL;
    sHeld[i].inBattle = 0;
    sHeld[i].owner = 0;
}

static void heldEnd(int i) {
    if (sHeld[i].e != NULL && heldOurs(i)) {
        effSoftDelete(sHeld[i].e);
    }
    heldForget(i);
}

static void heldSet(int i, EffectEntry* e, EventEntry* event) {
    sHeld[i].e = e;
    sHeld[i].work = e != NULL ? e->userdata : NULL;
    sHeld[i].type = e != NULL ? e->type : NULL;
    sHeld[i].inBattle = e != NULL ? e->inBattle : 0;
    sHeld[i].owner = pm64Owner(event, evtUnit(event, BTL_UNIT_SELF));
}

/* PM64's flame (eff/n64 FlameN64) burns until it is asked to go (a torch's). One lit for a moment (Fire Shell's
 * flames on the spinning shell, every 2-4 frames; a fire foe's spit) is asked to go `frames` on (then its own
 * 16-frame fade-out). Lit and never let go, Fire Shell's piled up by the hundred where the shell spun and along
 * its run: a yellow haze over the stage, Kooper a yellow ghost inside it, the effect pool full (playtest 1). */
#define BRIEF_FLAMES 64
static struct {
    EffectEntry* e;
    void* work;
    int left;
} sBrief[BRIEF_FLAMES];

static void briefForget(int i) {
    sBrief[i].e = NULL;
    sBrief[i].work = NULL;
    sBrief[i].left = 0;
}

EffectEntry* portPm64FlameBrief(int type, float x, float y, float z, float scale, int frames) {
    EffectEntry* e = effFlameN64Entry(type, x, y, z, scale);
    int i, slot = -1;
    if (e == NULL || e->userdata == NULL) {
        return e;
    }
    for (i = 0; i < BRIEF_FLAMES; i++) {
        if (sBrief[i].e == NULL) {
            slot = i;
            break;
        }
        if (slot < 0 || sBrief[i].left < sBrief[slot].left) {
            slot = i;
        }
    }
    if (sBrief[slot].e != NULL) {
        /* (all taken: the one nearest its end goes now) */
        if (effStillOurs(sBrief[slot].e, sBrief[slot].work, "FlameN64")) {
            effSoftDelete(sBrief[slot].e);
        }
    }
    sBrief[slot].e = e;
    sBrief[slot].work = e->userdata;
    sBrief[slot].left = frames > 0 ? frames : 1;
    return e;
}

/* each frame: the brief flames whose time is up asked to go; out of battle (a battle's effects freed with it) or
 * at a battle's start, only forgotten */
static void briefFrame(int out) {
    static int sWasIn = -1;
    int i;
    if (!out != sWasIn) {
        sWasIn = !out;
        for (i = 0; i < BRIEF_FLAMES; i++) {
            briefForget(i);
        }
    }
    for (i = 0; i < BRIEF_FLAMES; i++) {
        if (sBrief[i].e == NULL) {
            continue;
        }
        if (out || !effStillOurs(sBrief[i].e, sBrief[i].work, "FlameN64") ||
            (sBrief[i].e->flags & EFFECT_FLAG_DELETE_REQUESTED)) {
            briefForget(i);
        } else if (--sBrief[i].left <= 0) {
            effSoftDelete(sBrief[i].e);
            briefForget(i);
        }
    }
}

static void shockSized(EffectEntry* e, float wide, float tall);

static USER_FUNC(pm64Fx) {
    const int kind = evtGetValue(event, event->args[0]);
    const BattleUnit* unit = evtUnit(event, event->args[1]);
    const float up = (float)evtGetValue(event, event->args[2]);
    float x, y, z, wide, tall;
    EffectEntry* e;
    if (kind == 0 || kind == 2 || kind == 5) {
        int i;
        for (i = 0; i < HELD_COUNT; i++) {
            if (kind == 0 || i == (kind == 2 ? HELD_SPARK : HELD_GLOW)) {
                heldEnd(i);
            }
        }
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    x = unit->position.x;
    y = unit->position.y + up;
    z = unit->position.z + 5.0f;
    wide = (float)unit->width;
    tall = (float)unit->height;
    switch (kind) {
    case 1:
        effChargeEntry(1, 50, x, y, z, 1.0f);
        break;
    case 2:
        heldSet(HELD_SPARK, effSparkEntry(0, x, y, z), event);
        break;
    case 3:
        effKemuTestEntry(5, x, y, z, 1.0f);
        break;
    case 4:
        effSplashEntry(1, x, y, z, 0.8f);
        break;
    case 5:
        heldSet(HELD_GLOW, effAkariChargeN64Entry(0, 0, x, y, z, 1.0f), event);
        break;
    case 6:
        shockSized(effShockN64Entry(3, x, y, z, wide, tall), wide, tall); /* (sized to the target, as PM64's) */
        break;
    case 7:
        effThunderN64Entry(3, x, y, z, wide, tall);
        break;
    case 8:
        effOpukuWprotectN64Entry(0, PM64_FRAMES(60), x, y - up, z, 1.0f);
        break;
    case 9:
        e = effWhirlwindN64Entry(unit->faceDirection < 0, NULL, unit->sizeMultiplier, PM64_FRAMES(60));
        if (e == NULL || e->userdata == NULL) {
            break; /* (the effect pool full) */
        }
        ((EffWhirlwindN64Work*)e->userdata)->position.x = x;
        ((EffWhirlwindN64Work*)e->userdata)->position.y = y - up;
        ((EffWhirlwindN64Work*)e->userdata)->position.z = z;
        break;
    case 10:
        portPm64FlameBrief(0, x, y, z, 0.6f, PM64_FRAMES(8)); /* (lit for a moment, not a torch's) */
        break;
    case 11:
        effGuruguruN64Entry(0, 5, x, y, z, wide * 0.5f + 6.0f);
        break;
    case 12:
        effOpukuWcurtainN64Entry(0, PM64_FRAMES(40), x, y - up, z, 1.0f);
        break;
    case 13:
        effWaterDamageN64Entry(0, PM64_FRAMES(30), x, y, z, 1.0f);
        break;
    case 14:
        effAkariSflushN64Entry(0, PM64_FRAMES(20), x, y, z, 1.0f);
        break;
    case 15:
    case 16:
    case 17:
        /* Bombette's blast, small / big / huge, 20 above her */
        effBombN64Entry(kind - 15, x, y, z);
        break;
    case 18: /* (Bow's Fan Smack confetti) */
        effConfettiN64Entry(5, 40, x, y + tall * 0.5f, z, 1.0f);
        break;
    case 19: /* (a flash of light on him, 10 frames) */
        effLensflareN64Entry(0, PM64_FRAMES(10), x, y, z, 1.0f);
        break;
    case 20: /* (energy drawn in, 45 frames, at 1.8: the charge sparkles, longer and bigger) */
        effChargeEntry(1, PM64_FRAMES(45), x, y, z, 1.8f);
        break;
    case 21: /* (the flash of light outward) */
        effAkariSflushN64Entry(0, PM64_FRAMES(20), x, y, z, 2.5f);
        break;
    case 22:
        effStardustN64Entry(1, x, y, z, 40.0f);
        break;
    default:
        break;
    }
    return EVT_RETURN_DONE;
}

/* pm64Beam(kind, from, to, frames): from one unit to another: 1 a jet of water, 3 a big one (Squirt), 2 a bolt */
static USER_FUNC(pm64Beam) {
    const int kind = evtGetValue(event, event->args[0]);
    const BattleUnit* a = evtUnit(event, event->args[1]);
    const BattleUnit* b = evtUnit(event, event->args[2]);
    const int frames = PM64_FRAMES(evtGetValue(event, event->args[3])); /* (PM64's: doubled) */
    float ax, ay, bx, by;
    if (a == NULL || b == NULL) {
        return EVT_RETURN_DONE;
    }
    ax = a->position.x + (float)a->faceDirection * (float)a->width * 0.4f;
    ay = a->position.y + (float)a->height * 0.55f;
    bx = b->position.x;
    by = b->position.y + (float)b->height * 0.5f;
    if (kind == 1 || kind == 3) {
        effOpukuWgunN64Entry(0, frames, ax, ay, a->position.z + 5.0f, bx, by, b->position.z + 5.0f,
                             kind == 3 ? 2.0f : 1.0f); /* (3: Squirt's, PM64's full-charge size) */
    } else {
        effPokopiThunderN64Entry(0, frames, ax, ay, a->position.z + 5.0f, bx, by, b->position.z + 5.0f, 1.0f);
    }
    return EVT_RETURN_DONE;
}

/* PM64's backdrop dimming (Watt darkens the background behind the stage
 * while he charges). TTYD's own stage darkness (evt_batstage_set_stg_dark) is a black sheet before the stage, so it
 * dims the units too; this one dims only what lies behind the hindmost unit: black sheets drawn depth-tested
 * at four depths from 25 behind it to 100 behind (each a share of the dark), so the floor darkens gradually
 * toward the back rather than at a line, and the units, in front of all four, keep their light. */
static struct {
    float cur, from, to;
    int time, max;
} sBackdrop;

/* pm64Backdrop(alpha, frames): the backdrop's dark to alpha (0-255) over frames (TTYD frames: PM64_FRAMES(n) for
 * a PM64 count), at once for 0 */
static USER_FUNC(pm64Backdrop) {
    const int to = evtGetValue(event, event->args[0]);
    const int frames = evtGetValue(event, event->args[1]);
    sBackdrop.from = sBackdrop.cur;
    sBackdrop.to = (float)(to < 0 ? 0 : to > 255 ? 255 : to);
    sBackdrop.time = sBackdrop.max = frames > 0 ? frames : 0;
    if (frames <= 0) {
        sBackdrop.cur = sBackdrop.to;
    }
    return EVT_RETURN_DONE;
}
