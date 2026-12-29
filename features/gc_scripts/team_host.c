/* The Bros. Attacks and the duo moves in this game: the engine that their scripts (extern/paper_cut/src/common/bros_moves_pc.c and
 * duo_team_*_pc.c) are played with. A move is a run of beats, one fighter's each or both together: the script says how many frames from now
 * a hit lands, plays the move toward it and waits until the press has been judged. Paper Cut's own half of this for the GameCube game is
 * bros_attacks_pc.c, duo_team_pc.c and duo_pc.c; the numbers are theirs, 60 frames to the second as gcHostTime counts them. */
#include "gc.h"
#include "team_host.h"

#include "battle/battle.h"
#include "battle/battle_camera.h"
#include "battle/battle_event_cmd.h"
#include "battle/battle_event_default.h"
#include "battle/battle_sub.h"
#include "battle/battle_unit.h"
#include "evt/evt_audience.h"
#include "evt/evt_cmd.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "port/bros_moves.h"
#include "port/duo_team.h"
#include "port/team_beats.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void gcSetWeapon(const GcWeapon* from, BattleWeapon* w); /* units.c */
s32 weaponGetPowerDefault(BattleUnit* attacker, BattleWeapon* weapon, BattleUnit* target, BattleUnitPart* part);

#define WINDOW 5
#define PERFECT 1
#define FAIR_WINDOW 6
#define FAIR_STYLISH 4
#define FAIR_REACH 22
#define FAIR_REACH_STYLISH 18
#define FAIR_LEAD_MIN 18
#define MASH_FAST 80
#define MASH_FAIR 100
#define EARLY 12
#define ARM_GRACE 5
#define SHOW 30
#define STYLISH_WINDOW 3
#define HOLD_LATE 10
#define MASH_GOOD 12
#define MASH_PERFECT 20

/* ---------------------------------------------------------------- the moves */

static const struct {
    const char* key;
    int fp, stars, need[2];
    const char* list; /* the weapon that the menu's targets, and the hits, are made from */
} BROS[BA_COUNT] = {
    {"leapfrog", 2, 0, {NEED_JUMP, NEED_JUMP}, "MARIO_WEAPON_NORMAL_JUMP"},
    {"catapult", 4, 1, {NEED_JUMP, NEED_HAMMER}, "MARIO_WEAPON_NORMAL_JUMP"},
    {"pinwheel", 5, 2, {NEED_JUMP, NEED_JUMP}, "ITEM_BADGE_TUGITUGI_JUMP"},
    {"ember", 5, 3, {NEED_NONE, NEED_NONE}, "ITEM_WEAPON_FIRE_FLOWER"},
    {"fault", 6, 4, {NEED_HAMMER, NEED_HAMMER}, "MARIO_WEAPON_JISHIN_HAMMER"},
    {"piggyback", 4, 5, {NEED_HAMMER, NEED_NONE}, "MARIO_WEAPON_NORMAL_HAMMER"},
    {"encore", 3, 6, {NEED_NONE, NEED_NONE}, "MARIO_WEAPON_NORMAL_JUMP"},
};

enum { EXTRA_NONE, EXTRA_BURN, EXTRA_DIZZY, EXTRA_SLEEP };
/* What each duo move is good for. */
enum {
    ROLE_PIERCE = 1 << 0,
    ROLE_DEF_DOWN = 1 << 1,
    ROLE_SURE = 1 << 2,
    ROLE_GROUND = 1 << 3,
    ROLE_FLIP = 1 << 4,
    ROLE_COUNTER = 1 << 5,
    ROLE_STYLISH = 1 << 6,
    ROLE_UNGUARD = 1 << 7,
    ROLE_ATK_DOWN = 1 << 8,
};
static const struct {
    const char* key;
    int party, rank, fp, isHammer;
    int hero[3], partner[3]; /* by the boots or the hammer; by his rank */
    int bonus;               /* for the partner's hit when both were good */
    int element, status, roles;
    EvtWord* script;
    const PortTeamPoses* poses;
} DUOS[TEAM_DUOS] = {
    {"twin_bonk", 1, 0, 3, 0, {1, 2, 3}, {1, 2, 3}, 1, ELEMENT_NORMAL, EXTRA_NONE, ROLE_PIERCE, duo_twin_bonk, &gDuoPosesGoombella},
    {"shell_stomp", 2, 0, 3, 0, {1, 2, 3}, {2, 3, 4}, 1, ELEMENT_NORMAL, EXTRA_NONE, ROLE_DEF_DOWN | ROLE_COUNTER, duo_shell_stomp, &gDuoPosesKoops},
    {"flutter_drop", 4, 0, 3, 0, {1, 2, 3}, {1, 2, 3}, 1, ELEMENT_NORMAL, EXTRA_NONE, ROLE_SURE, duo_flutter_drop, &gDuoPosesYoshi},
    {"cloud_crush", 5, 0, 4, 0, {1, 2, 3}, {2, 3, 4}, 1, ELEMENT_NORMAL, EXTRA_NONE, ROLE_GROUND, duo_cloud_crush, &gDuoPosesFlurrie},
    {"shade_smash", 6, 0, 3, 1, {1, 2, 3}, {1, 2, 3}, 1, ELEMENT_FIRE, EXTRA_BURN, 0, duo_shade_smash, &gDuoPosesVivian},
    {"blast_bounce", 3, 0, 4, 0, {1, 2, 3}, {2, 3, 4}, 1, ELEMENT_EXPLOSION, EXTRA_NONE, ROLE_FLIP | ROLE_COUNTER, duo_blast_bounce, &gDuoPosesBobbery},
    {"slap_smash", 7, 0, 3, 1, {1, 2, 3}, {1, 2, 3}, 1, ELEMENT_NORMAL, EXTRA_NONE, ROLE_STYLISH, duo_slap_smash, &gDuoPosesMowz},
    {"bonk_barrage", 1, 2, 6, 0, {2, 3, 4}, {3, 4, 5}, 2, ELEMENT_NORMAL, EXTRA_DIZZY, ROLE_PIERCE, duo_bonk_barrage, &gDuoPosesGoombella},
    {"shell_quake", 2, 2, 6, 1, {2, 3, 4}, {3, 4, 5}, 2, ELEMENT_NORMAL, EXTRA_DIZZY, ROLE_DEF_DOWN | ROLE_FLIP, duo_shell_quake, &gDuoPosesKoops},
    {"yoshi_rush", 4, 2, 6, 0, {2, 3, 4}, {3, 4, 5}, 2, ELEMENT_NORMAL, EXTRA_NONE, ROLE_SURE | ROLE_ATK_DOWN, duo_yoshi_rush, &gDuoPosesYoshi},
    {"gale_crush", 5, 2, 6, 0, {2, 3, 4}, {3, 4, 5}, 2, ELEMENT_NORMAL, EXTRA_SLEEP, ROLE_GROUND, duo_gale_crush, &gDuoPosesFlurrie},
    {"inferno_smash", 6, 2, 6, 1, {2, 3, 4}, {3, 4, 5}, 2, ELEMENT_FIRE, EXTRA_BURN, ROLE_UNGUARD, duo_inferno_smash, &gDuoPosesVivian},
    {"mega_blast", 3, 2, 7, 0, {2, 3, 4}, {4, 5, 6}, 2, ELEMENT_EXPLOSION, EXTRA_NONE, ROLE_FLIP | ROLE_COUNTER | ROLE_PIERCE, duo_mega_blast, &gDuoPosesBobbery},
    {"dizzy_smash", 7, 2, 6, 1, {2, 3, 4}, {3, 4, 5}, 2, ELEMENT_NORMAL, EXTRA_DIZZY, ROLE_STYLISH, duo_dizzy_smash, &gDuoPosesMowz},
};
/* Each partner's first move, which his half is made from. */
static const char* const PARTNER_WEAPONS[8] = {
    NULL, "PARTY_WEAPON_PKR_NORMAL_JUMP", "PARTY_WEAPON_PNK_NORMAL_ATTACK", "PARTY_WEAPON_PBM_NORMAL", "PARTY_WEAPON_PYS_NORMAL",
    "PARTY_WEAPON_PWD_NORMAL", "PARTY_WEAPON_PTR_NORMAL", "PARTY_WEAPON_PCR_NORMAL_L"};

static BattleWeapon sHeader[TEAM_MOVES], sHit[TEAM_MOVES][2]; /* a Bros. Attack's second is Ember Fan's fire that burns; a duo move's his partner's */
static int sBuilt[TEAM_MOVES];
static int sHasJobs = 1;
static char sTags[TEAM_MOVES][3][40];

#define REACH_FLAGS (TARGET_PROP_NO_FLOATING | TARGET_PROP_NO_CEILING | TARGET_PROP_NO_FLOATING_2 | TARGET_PROP_FRONTMOST)
#define SPIKE_SAFE (COUNTER_RESIST_TOP_SPIKY | COUNTER_RESIST_PREEMPTIVE_SPIKY | COUNTER_RESIST_FRONT_SPIKY)

static void clearStatuses(BattleWeapon* w) {
    memset(&w->sleepChance, 0, (size_t)((u8*)&w->pad_AE - (u8*)&w->sleepChance));
}
static int getFrom(const char* name, BattleWeapon* w) {
    GcWeapon from;
    if (name == NULL || !gcHostGetWeapon(name, &from)) {
        return 0;
    }
    gcSetWeapon(&from, w);
    clearStatuses(w);
    w->hpDamageFn = weaponGetPowerDefault;
    return 1;
}
static void makeHit(BattleWeapon* w, const BattleWeapon* from) {
    *w = *from;
    w->attackEvtScript = NULL;
    w->baseFpCost = w->baseSpCost = 0;
}
static void addRoles(BattleWeapon* w, int roles, int half) {
    if (roles & ROLE_PIERCE) {
        w->special |= SPECIAL_PIERCES_DEFENSE;
    }
    if (roles & ROLE_SURE) {
        w->special |= SPECIAL_ALWAYS_HITS;
        w->targetPropertyFlags &= ~(u32)(TARGET_PROP_NO_FLOATING | TARGET_PROP_NO_FLOATING_2);
    }
    if (roles & ROLE_GROUND) {
        w->special |= SPECIAL_GROUNDS_WINGED;
    }
    if (half != 1) {
        return;
    }
    if (roles & ROLE_FLIP) {
        w->special |= SPECIAL_FLIPS_SHELLED | SPECIAL_FLIPS_BOMB_FLIPPABLE;
    }
    if (roles & ROLE_COUNTER) {
        w->counterResistFlags |= COUNTER_RESIST_FRONT_SPIKY | COUNTER_RESIST_PREEMPTIVE_SPIKY | COUNTER_RESIST_FIERY | COUNTER_RESIST_EXPLOSIVE;
    }
    if (roles & ROLE_UNGUARD) {
        w->special |= SPECIAL_UNGUARDABLE;
    }
    if (roles & ROLE_DEF_DOWN) {
        w->defChangeChance = 100, w->defChangeTime = 2, w->defChangeStrength = -1;
    }
    if (roles & ROLE_ATK_DOWN) {
        w->atkChangeChance = 100, w->atkChangeTime = 2, w->atkChangeStrength = -1;
    }
}

static EvtWord duo_team_event[];

static int build(int m) {
    BattleWeapon hero, partner;
    BattleWeapon* const h = &sHeader[m];
    if (m < 0 || m >= TEAM_MOVES) {
        return 0;
    }
    if (sHasJobs != teamHostHasJobs()) {
        sHasJobs = teamHostHasJobs();
        memset(sBuilt, 0, sizeof(sBuilt)); /* (switched on or off since) */
    }
    if (sBuilt[m]) {
        return 1;
    }
    if (m < TEAM_BROS) {
        if (!getFrom(BROS[m].list, &hero) && !getFrom(BROS[m].need[0] == NEED_HAMMER ? "MARIO_WEAPON_NORMAL_HAMMER" : "MARIO_WEAPON_NORMAL_JUMP", &hero)) {
            return 0;
        }
        makeHit(&sHit[m][0], &hero);
        if (m == BA_CATAPULT) {
            sHit[m][0].targetPropertyFlags &= ~(u32)REACH_FLAGS; /* the drop comes from high above */
            sHit[m][0].special |= SPECIAL_GROUNDS_WINGED;
        } else if (m == BA_PINWHEEL) {
            sHit[m][0].special |= SPECIAL_PIERCES_DEFENSE;
        } else if (m == BA_FAULT) {
            sHit[m][0].special |= SPECIAL_FLIPS_SHELLED;
        } else if (m == BA_PIGGYBACK) {
            sHit[m][0].targetPropertyFlags &= ~(u32)(TARGET_PROP_NO_FLOATING | TARGET_PROP_NO_FLOATING_2);
            sHit[m][0].counterResistFlags |= SPIKE_SAFE;
        }
        sHit[m][1] = sHit[m][0];
        if (m == BA_EMBER) {
            sHit[m][1].burnChance = 100, sHit[m][1].burnTime = 2;
        }
        *h = hero;
        h->baseFpCost = (s8)BROS[m].fp;
        h->attackEvtScript = bros_attack_event;
        h->targetPropertyFlags = sHit[m][0].targetPropertyFlags;
        h->counterResistFlags = sHit[m][0].counterResistFlags;
        snprintf(sTags[m][0], sizeof(sTags[m][0]), "pc_bros_name_%s", BROS[m].key);
        snprintf(sTags[m][1], sizeof(sTags[m][1]), "pc_bros_desc_%s", BROS[m].key);
        snprintf(sTags[m][2], sizeof(sTags[m][2]), "pc_bros_ac_%s", BROS[m].key);
    } else {
        const int d = m - TEAM_BROS;
        if (!getFrom(DUOS[d].isHammer ? "MARIO_WEAPON_NORMAL_HAMMER" : "MARIO_WEAPON_NORMAL_JUMP", &hero) ||
            !getFrom(PARTNER_WEAPONS[DUOS[d].party], &partner)) {
            return 0;
        }
        makeHit(&sHit[m][0], &hero);
        makeHit(&sHit[m][1], &partner);
        sHit[m][1].element = (u8)DUOS[d].element;
        if (DUOS[d].status == EXTRA_BURN) {
            sHit[m][1].burnChance = 100, sHit[m][1].burnTime = 2;
        } else if (DUOS[d].status == EXTRA_DIZZY) {
            sHit[m][1].dizzyChance = 80, sHit[m][1].dizzyTime = 2;
        } else if (DUOS[d].status == EXTRA_SLEEP) {
            sHit[m][1].sleepChance = 80, sHit[m][1].sleepTime = 2;
        }
        *h = hero;
        h->baseFpCost = (s8)DUOS[d].fp;
        h->attackEvtScript = duo_team_event;
        h->targetPropertyFlags |= partner.targetPropertyFlags & (REACH_FLAGS | TARGET_PROP_SHELL_TOSS_LIKE | TARGET_PROP_NO_SHELL_SHIELDED);
        if (sHasJobs) {
            addRoles(&sHit[m][0], DUOS[d].roles, 0);
            addRoles(&sHit[m][1], DUOS[d].roles, 1);
            addRoles(h, DUOS[d].roles, 2);
        }
        snprintf(sTags[m][0], sizeof(sTags[m][0]), "pc_duo_name_%s", DUOS[d].key);
        snprintf(sTags[m][1], sizeof(sTags[m][1]), "pc_duo_role_%s", DUOS[d].key);
        snprintf(sTags[m][2], sizeof(sTags[m][2]), "pc_duo_ac");
    }
    h->special &= ~SPECIAL_USABLE_IF_CONFUSED;
    h->baseSpCost = 0;
    h->name = sTags[m][0];
    h->description = sTags[m][1];
    h->acHelpMsg = sTags[m][2];
    sBuilt[m] = 1;
    return 1;
}

/* ---------------------------------------------------------------- the move that plays */

enum { BEAT_TIMED, BEAT_STYLISH, BEAT_HOLD, BEAT_MASH };

typedef struct Beat {
    int armed, kind;
    int mark, start; /* the frame its hit lands, and the one it was armed in */
    int window, perfect, late;
    int judged, result, heldFrom, pressedAt, presses, shownTill, automatic;
    int key, told; /* in a shared battle: which beat of the move it is, and that this game has said its part */
} Beat;

static struct {
    int active, move;
    int actor, other, unit[2]; /* the two by slot: Mario, and his brother or partner */
    int one, frame;
    Beat beat[2];
    int last, goods, rated, perfects, beats, first, launch;
    int result[2]; /* the halves' of a duo move */
    int press[2], busy[2], pump[2];
    Vec scale0[2];
    int squashAt[2];
    f32 squashX[2], squashY[2];
    int under[2];
    int script, after, countered;
    int flower, ratingSide, ratingDir, rampSlow, finale, slotNext;
    int armed; /* beats so far */
} sBA;
static int sDark;
static float sDarkness;

static int isDuo(void) {
    return sBA.move >= TEAM_BROS;
}
static int slotOf(int unit) {
    return unit == sBA.unit[1] ? 1 : 0;
}
static const char* slotName(int s) {
    return s == 0 ? "Mario" : isDuo() ? "the partner" : "Luigi";
}
static BattleUnit* unitAt(int id) {
    return BattleGetUnitPtr(_battleWorkPointer, id);
}
static BattleUnit* unitOf(EventEntry* event, EvtWord arg) {
    return unitAt(BattleTransID(event, evtGetValue(event, arg)));
}
static int alive(const BattleUnit* u) {
    return u != NULL && u->currentHp > 0 && !BtlUnit_CheckStatus((BattleUnit*)u, STATUS_INSTANT_KILL);
}

static void underFrame(int all) {
    int s;
    for (s = 0; s < 2; s++) {
        const BattleUnit* const u = unitAt(sBA.unit[s]);
        if (u != NULL && !all && isDuo() && u->position.y < u->homePosition.y - 4.0f) {
            teamHostAlpha(sBA.unit[s], 0); /* down in the shadow */
            sBA.under[s] = 1;
        } else if (sBA.under[s]) {
            teamHostAlpha(sBA.unit[s], 255);
            sBA.under[s] = 0;
        }
    }
}
static void restore(void) {
    int s;
    underFrame(1);
    for (s = 0; s < 2; s++) {
        BattleUnit* const u = unitAt(sBA.unit[s]);
        if (u != NULL && sBA.squashAt[s] >= 0) {
            u->scale = sBA.scale0[s];
        }
        sBA.squashAt[s] = -1;
    }
    sDark = 0;
}
static void finish(const char* why) {
    if (!sBA.active) {
        return;
    }
    fprintf(stderr, "[team] %s ends: %d of %d beats good%s\n", teamMoveKey(sBA.move), sBA.goods, sBA.beats, why);
    fflush(stderr);
    restore();
    sBA.active = 0;
    teamHostFinish(sBA.move, sBA.actor, sBA.other, sBA.beats > 0 && sBA.goods == sBA.beats);
}

static int begin(int move, int actor) {
    int pair[2], s;
    memset(&sBA, 0, sizeof(sBA));
    sBA.squashAt[0] = sBA.squashAt[1] = -1;
    sBA.move = move;
    if (move < 0 || !build(move) || !teamHostGetPair(move, actor, pair) || unitAt(pair[0]) == NULL || unitAt(pair[1]) == NULL) {
        return 0;
    }
    sBA.active = 1;
    sBA.actor = actor;
    sBA.unit[0] = pair[0], sBA.unit[1] = pair[1];
    sBA.other = actor == pair[0] ? pair[1] : pair[0];
    for (s = 0; s < 2; s++) {
        sBA.scale0[s] = unitAt(pair[s])->scale;
        teamHostTakePress(s); /* the one that chose the move is none of its presses */
    }
    teamHostBegin(move, actor, sBA.other, &sBA.one);
    fprintf(stderr, "[team] %s (%s's turn, %s)\n", teamMoveKey(move), slotName(slotOf(actor)), sBA.one ? "one player" : "two players");
    fflush(stderr);
    return 1;
}

static int level(int value) {
    return value < 1 ? 1 : value > 3 ? 3 : value;
}
static int powerOf(int kind, int r, int unit) {
    const int good = r >= 1, boots = level(teamHostGetBoots()), hammer = level(teamHostGetHammer());
    int p;
    switch (kind) {
        case HIT_LEAP: p = boots + good + (sBA.beats >= BEATS_LEAP && r >= 2 ? 2 : 0); break;
        case HIT_CATAPULT: p = 2 * boots + (sBA.launch >= 1) + (sBA.launch >= 2) + good; break;
        case HIT_PIGJUMP: p = 1 + good; break;
        case HIT_PIGTOP: p = hammer + good; break;
        case HIT_PINWHEEL: p = boots + good; break;
        case HIT_PINWHEEL2: p = boots; break;
        case HIT_EMBER: p = 2 + r; break;
        case HIT_FAULT: p = hammer + (sBA.goods > 5 ? 5 : sBA.goods) / 2 + (r >= 2 ? 2 : good); break;
        case HIT_PIGGYBACK: p = 2 * hammer + (sBA.first >= 1) + good; break;
        default: p = 1 + (sBA.goods >= BEATS_ENCORE); break;
    }
    if (kind == HIT_LEAP || kind == HIT_CATAPULT || kind == HIT_PINWHEEL || kind == HIT_PINWHEEL2 || kind == HIT_ENCORE) {
        p += teamHostGetJumpman(unit);
    } else if (kind != HIT_EMBER) {
        p += teamHostGetHammerman(unit);
    }
    return p;
}
static void setPower(BattleWeapon* w, int power) {
    int i;
    for (i = 0; i < 8; i++) {
        w->hpDamageWork[i] = (u32)power;
    }
}
static int duoPower(int half) {
    const int d = sBA.move - TEAM_BROS, r = sBA.result[half], unit = sBA.unit[half];
    int p;
    if (half == 0) {
        p = DUOS[d].hero[level(DUOS[d].isHammer ? teamHostGetHammer() : teamHostGetBoots()) - 1];
        p += DUOS[d].isHammer ? teamHostGetHammerman(unit) : teamHostGetJumpman(unit);
    } else {
        const int rank = teamHostGetRank(unit);
        p = DUOS[d].partner[rank < 0 ? 0 : rank > 2 ? 2 : rank];
        p += sBA.result[0] >= 1 && r >= 1 ? DUOS[d].bonus : 0;
    }
    return p + (r >= 1) + (r >= 2);
}

/* ---- the scripts' functions, in the order of a move */

/* Pinwheel Line needs a foe that it can land on. */
static int lineHasFoe(int actor) {
    int i;
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* const u = unitAt(i);
        if (u != NULL && u->alliance != unitAt(actor)->alliance && alive(u) && !(u->attributeFlags & UNIT_ATTR_NOT_SAMPLED_AS_TARGET) &&
            !teamHostWouldCounter(actor, i, 1, &sHit[BA_PINWHEEL][0])) {
            return 1;
        }
    }
    return 0;
}

USER_FUNC(baBegin) {
    EvtWord* const args = event->args;
    const int actor = event->unitId, move = teamMoveOf((const void*)evtGetValue(event, args[0]));
    evtSetValue(event, args[3], -1);
    if (move < 0 || move >= TEAM_BROS || (move == BA_PINWHEEL && !lineHasFoe(actor)) || !begin(move, actor)) {
        return EVT_RETURN_DONE;
    }
    sBA.script = event->eventId;
    evtSetValue(event, args[1], sBA.actor);
    evtSetValue(event, args[2], sBA.other);
    evtSetValue(event, args[3], move);
    return EVT_RETURN_DONE;
}
/* (header, out Mario, out the partner, out the script; 0: none) */
USER_FUNC(duoTeamBegin) {
    EvtWord* const args = event->args;
    const int move = teamMoveOf((const void*)evtGetValue(event, args[0]));
    evtSetValue(event, args[3], 0);
    if (move < TEAM_BROS || !begin(move, event->unitId)) {
        return EVT_RETURN_DONE;
    }
    sBA.script = event->eventId;
    evtSetValue(event, args[1], sBA.unit[0]);
    evtSetValue(event, args[2], sBA.unit[1]);
    evtSetValue(event, args[3], (EvtWord)DUOS[move - TEAM_BROS].script);
    return EVT_RETURN_DONE;
}
USER_FUNC(baEnd) {
    finish("");
    return EVT_RETURN_DONE;
}
USER_FUNC(baPaid) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    if ((int)evtGetValue(event, event->args[1]) < 0) {
        evtSetValue(event, event->args[2], u != NULL ? u->currentFp : 0);
    }
    return EVT_RETURN_DONE;
}

USER_FUNC(baPose) {
    static const char* const MARIO[TP_ROLE_COUNT] = {"M_I_Y", "M_J_1B", "M_J_1D", "M_N_7", "M_D_2", "M_U_3", "M_V_1", "M_V_2", "M_S_1"};
    const BattleUnit* const u = unitOf(event, event->args[0]);
    int role = (int)evtGetValue(event, event->args[1]);
    if (u == NULL) {
        return EVT_RETURN_DONE;
    }
    role = role < 0 ? 0 : role >= TP_ROLE_COUNT ? TP_ROLE_COUNT - 1 : role;
    teamHostPose(u->unitId, isDuo() && u->unitId == sBA.unit[1] ? DUOS[sBA.move - TEAM_BROS].poses->pose[role] : MARIO[role],
                 role == TP_VICTORY || role == TP_FIST ? BTL_POSE_APPEAL : role == TP_HURT ? BTL_POSE_DAMAGE : BTL_POSE_STAY);
    return EVT_RETURN_DONE;
}

static void arm(int s, int kind, int frames) {
    Beat* const b = &sBA.beat[s];
    const int more = 2 * teamHostGetSimplifier(sBA.unit[s]), assist = teamHostGetAssist();
    memset(b, 0, sizeof(*b));
    b->armed = 1, b->kind = kind;
    b->key = ++sBA.armed;
    b->start = sBA.frame, b->mark = sBA.frame + frames;
    b->heldFrom = b->pressedAt = -1;
    b->window = kind == BEAT_STYLISH ? STYLISH_WINDOW : kind == BEAT_HOLD ? HOLD_LATE : WINDOW;
    b->perfect = kind == BEAT_HOLD ? 3 : PERFECT;
    if (assist == 1) {
        b->window *= 2, b->perfect *= 2;
    }
    b->window += more + 2 * teamHostGetTeamLevel();
    b->late = b->window;
    if (!teamHostIsFast() && (kind == BEAT_TIMED || kind == BEAT_STYLISH)) {
        /* A pace that a press in answer to the button can keep. */
        const int stylish = kind == BEAT_STYLISH, wider = b->window - (stylish ? STYLISH_WINDOW : WINDOW);
        const int reach = (stylish ? FAIR_REACH_STYLISH : FAIR_REACH) - frames;
        b->window = (stylish ? FAIR_STYLISH : FAIR_WINDOW) + wider;
        b->late = b->window > reach + wider ? b->window : reach + wider;
    }
    b->automatic = assist == 2;
}
static s32 armFor(EventEntry* event, int kind) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    if (sBA.active && u != NULL) {
        arm(slotOf(u->unitId), kind, (int)evtGetValue(event, event->args[1]));
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baArm) { return armFor(event, BEAT_TIMED); }
USER_FUNC(baArmStylish) { return armFor(event, BEAT_STYLISH); }
USER_FUNC(baArmHold) { return armFor(event, BEAT_HOLD); }
USER_FUNC(baArmMash) {
    if (sBA.active) {
        const int frames = (int)evtGetValue(event, event->args[0]);
        arm(0, BEAT_MASH, teamHostIsFast() ? frames : frames * MASH_FAIR / MASH_FAST);
        sBA.beat[1].armed = 0;
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baArmTogether) {
    if (sBA.active) {
        const int frames = (int)evtGetValue(event, event->args[0]);
        arm(0, BEAT_TIMED, frames);
        arm(1, BEAT_TIMED, frames);
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baWaitMark) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    return !sBA.active || u == NULL || sBA.frame >= sBA.beat[slotOf(u->unitId)].mark + (int)evtGetValue(event, event->args[1]) ? EVT_RETURN_DONE
                                                                                                                              : EVT_RETURN_BLOCK;
}

static void tally(int s, int result) {
    static const char* const KINDS[] = {"timed", "stylish", "hold", "mash"};
    sBA.last = result;
    sBA.beats++;
    sBA.goods += result >= 1;
    sBA.perfects += result >= 2;
    if (sBA.beats == 1) {
        sBA.first = result;
    }
    if (sBA.beat[s].kind == BEAT_HOLD) {
        sBA.launch = result;
    }
    fprintf(stderr, "[team] beat %d: %s %s %d, window %d\n", sBA.beats, slotName(s), KINDS[sBA.beat[s].kind], result, sBA.beat[s].window);
    fflush(stderr);
}
USER_FUNC(baWaitJudged) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    Beat* b;
    if (!sBA.active || u == NULL) {
        evtSetValue(event, event->args[1], 0);
        return EVT_RETURN_DONE;
    }
    b = &sBA.beat[slotOf(u->unitId)];
    if (b->armed && (!b->judged || (b->kind != BEAT_HOLD && sBA.frame < b->mark))) {
        return EVT_RETURN_BLOCK;
    }
    b->armed = 0;
    tally(slotOf(u->unitId), b->result);
    evtSetValue(event, event->args[1], b->result);
    return EVT_RETURN_DONE;
}
USER_FUNC(baWaitMash) {
    Beat* const b = &sBA.beat[0];
    if (sBA.active && b->armed && !b->judged) {
        return EVT_RETURN_BLOCK;
    }
    if (sBA.active) {
        b->armed = 0;
        tally(0, b->result);
    }
    evtSetValue(event, event->args[0], sBA.active ? b->result : 0);
    return EVT_RETURN_DONE;
}
USER_FUNC(baWaitTogether) {
    Beat* const b = sBA.beat;
    int r = 0;
    if (sBA.active) {
        if ((b[0].armed && !b[0].judged) || (b[1].armed && !b[1].judged) || sBA.frame < b[0].mark) {
            return EVT_RETURN_BLOCK;
        }
        b[0].armed = b[1].armed = 0;
        r = b[0].result < b[1].result ? b[0].result : b[1].result;
        tally(0, b[0].result);
        tally(1, b[1].result);
        sBA.last = r;
    }
    evtSetValue(event, event->args[0], r);
    return EVT_RETURN_DONE;
}

USER_FUNC(baPower) {
    const BattleUnit* const u = unitOf(event, event->args[1]);
    if (sBA.active && !isDuo() && u != NULL) {
        const int power = powerOf((int)evtGetValue(event, event->args[0]), sBA.last, u->unitId);
        setPower(&sHit[sBA.move][0], power);
        setPower(&sHit[sBA.move][1], power);
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baWeapon) {
    const int m = isDuo() ? 0 : sBA.move;
    const int isSecond = (int)evtGetValue(event, event->args[0]) != 0 || (m == BA_EMBER && sBA.last >= 2);
    evtSetValue(event, event->args[1], (EvtWord)&sHit[m][isSecond]);
    return EVT_RETURN_DONE;
}
USER_FUNC(duoHalf) {
    const int half = (int)evtGetValue(event, event->args[0]) != 0;
    if (sBA.active && isDuo()) {
        sBA.result[half] = (int)evtGetValue(event, event->args[1]);
        setPower(&sHit[sBA.move][half], duoPower(half));
        if (half == 1 && sHasJobs && sBA.result[1] >= 1 && (DUOS[sBA.move - TEAM_BROS].roles & ROLE_STYLISH)) {
            teamHostStylish(sBA.unit[1], 2, 0); /* Ms. Mowz plays to the crowd */
        }
        fprintf(stderr, "[team] half %d: power %d\n", half, duoPower(half));
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(duoWeapon) {
    evtSetValue(event, event->args[1], (EvtWord)&sHit[isDuo() ? sBA.move : TEAM_BROS][(int)evtGetValue(event, event->args[0]) != 0]);
    return EVT_RETURN_DONE;
}
USER_FUNC(duoPartnerFloat) {
    return EVT_RETURN_DONE; /* this game's Flurrie floats by her poses */
}

USER_FUNC(baWhose) {
    evtSetValue(event, event->args[1], ((int)evtGetValue(event, event->args[0]) & 1) ? sBA.other : sBA.actor);
    return EVT_RETURN_DONE;
}
static s32 setLead(EventEntry* event, int fast, int fastStep, int fair, int fairStep) {
    const int n = (int)evtGetValue(event, event->args[0]), isFast = teamHostIsFast();
    const int f = isFast ? fast - fastStep * n : fair - fairStep * n, least = isFast ? 14 : FAIR_LEAD_MIN;
    evtSetValue(event, event->args[1], f < least ? least : f);
    return EVT_RETURN_DONE;
}
USER_FUNC(baLead) { return setLead(event, 20, 4, 24, 3); }
USER_FUNC(baLeadFault) { return setLead(event, 30, 6, 32, 5); }

USER_FUNC(baGoOn) {
    evtSetValue(event, event->args[3], sBA.active && sBA.last >= 1 && evtGetValue(event, event->args[0]) < evtGetValue(event, event->args[1]) &&
                                           alive(unitOf(event, event->args[2])));
    return EVT_RETURN_DONE;
}
USER_FUNC(baDuo) {
    evtSetValue(event, event->args[0], sBA.active && isDuo());
    return EVT_RETURN_DONE;
}
USER_FUNC(baAlive) {
    evtSetValue(event, event->args[1], alive(unitOf(event, event->args[0])));
    return EVT_RETURN_DONE;
}
/* (attacker, target in and out, out part, out found, weapon) */
USER_FUNC(baNextFoe) {
    EvtWord* const args = event->args;
    const BattleUnit* const a = unitOf(event, args[0]);
    const BattleUnit* const was = unitOf(event, args[1]);
    const BattleUnit* best = NULL;
    f32 nearest = 1.0e9f;
    int i;
    for (i = 0; a != NULL && i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* const u = unitAt(i);
        f32 d;
        if (u == NULL || u == was || u->alliance == a->alliance || !alive(u) || (u->attributeFlags & UNIT_ATTR_NOT_SAMPLED_AS_TARGET) ||
            BtlUnit_GetPartsPtr((BattleUnit*)u, 1) == NULL || teamHostWouldCounter(a->unitId, i, 1, (const void*)evtGetValue(event, args[4]))) {
            continue;
        }
        d = fabsf(u->position.x - (was != NULL ? was->position.x : 0.0f));
        if (d < nearest) {
            nearest = d;
            best = u;
        }
    }
    evtSetValue(event, args[3], best != NULL);
    if (best != NULL) {
        evtSetValue(event, args[1], best->unitId);
        evtSetValue(event, args[2], 1);
        fprintf(stderr, "[team] on to unit %d\n", best->unitId);
    }
    return EVT_RETURN_DONE;
}

USER_FUNC(baPrize) {
    int lv = 2 + (sBA.last >= 2) + (sBA.rampSlow ? (sBA.rated + 1) / 2 : sBA.rated) + (sBA.rated == 0 && sBA.goods >= 3);
    if (sBA.finale == 2 && sBA.goods == sBA.beats) {
        lv = 6;
    } else if (sBA.finale != 0 && lv > 5) {
        lv = 5;
    }
    evtSetValue(event, event->args[0], lv > 6 ? 6 : lv);
    return EVT_RETURN_DONE;
}
USER_FUNC(baGoodAny) {
    evtSetValue(event, event->args[0], sBA.goods > 0);
    return EVT_RETURN_DONE;
}
USER_FUNC(baFinisher) {
    evtSetValue(event, event->args[0], sBA.active && sBA.beats > 0 && sBA.goods == sBA.beats);
    return EVT_RETURN_DONE;
}
USER_FUNC(baArmed) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    const Beat* const b = u != NULL ? &sBA.beat[slotOf(u->unitId)] : NULL;
    evtSetValue(event, event->args[1], sBA.active && b != NULL && b->armed && !b->judged);
    return EVT_RETURN_DONE;
}
USER_FUNC(baBusy) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    if (u != NULL) {
        sBA.busy[slotOf(u->unitId)] = evtGetValue(event, event->args[1]) != 0;
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baWaitIdle) {
    const int id = (int)evtGetValue(event, event->args[0]);
    const BattleUnit* const u = id == -1 ? NULL : unitOf(event, event->args[0]);
    const int isBusy = id == -1 ? sBA.busy[0] || sBA.busy[1] : u != NULL && sBA.busy[slotOf(u->unitId)];
    return sBA.active && isBusy ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}
USER_FUNC(baWaitWalks) { return sBA.busy[0] || sBA.busy[1] ? EVT_RETURN_BLOCK : EVT_RETURN_DONE; }
USER_FUNC(baWaitFrame) { return sBA.active && sBA.frame < (int)evtGetValue(event, event->args[0]) ? EVT_RETURN_BLOCK : EVT_RETURN_DONE; }

USER_FUNC(baSpot) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    const int first = u != NULL && u->unitId == sBA.actor;
    int off = first ? 50 : 85, depth = first ? -5 : 10;
    if (sBA.move == BA_CATAPULT) {
        off = first ? 70 : 100, depth = first ? 0 : -4;
    } else if (sBA.move == BA_PIGGYBACK) {
        off = first ? PIG_RIDER : PIG_HOIST, depth = 0;
    }
    evtSetValue(event, event->args[1], off);
    evtSetValue(event, event->args[2], depth);
    return EVT_RETURN_DONE;
}
USER_FUNC(baNotBehindHome) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    if (sBA.active && (sBA.move == BA_EMBER || sBA.move == BA_PIGGYBACK) && u != NULL &&
        (int)evtGetValue(event, event->args[1]) < (int)u->homePosition.x + 16) {
        evtSetValue(event, event->args[1], (int)u->homePosition.x + 16);
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baHammerPose) {
    static const char* const POSES[3][4] = {
        {"M_H_1A", "M_H_1B", "M_H_1C", "M_H_13"}, {"M_H_5A", "M_H_5B", "M_H_5C", "M_H_14"}, {"M_H_9A", "M_H_9B", "M_H_9C", "M_H_15"}};
    const int which = (int)evtGetValue(event, event->args[0]);
    evtSetValue(event, event->args[1], (EvtWord)POSES[level(teamHostGetHammer()) - 1][which < 0 ? 0 : which > 3 ? 3 : which]);
    return EVT_RETURN_DONE;
}
USER_FUNC(baStylishPose) {
    static const char* const POSES[3] = {"M_A_4", "M_A_5", "M_A_6"};
    const int n = (int)evtGetValue(event, event->args[0]);
    evtSetValue(event, event->args[1], (EvtWord)POSES[(n < 0 ? 0 : n) % 3]);
    return EVT_RETURN_DONE;
}
USER_FUNC(baSquash) {
    static const f32 SHAPES[4][2] = {{1.25f, 0.75f}, {0.85f, 1.2f}, {1.12f, 0.88f}, {1.22f, 0.72f}};
    const BattleUnit* const u = unitOf(event, event->args[0]);
    const int shape = (int)evtGetValue(event, event->args[1]) & 3;
    if (sBA.active && u != NULL && (u->unitId == sBA.unit[0] || u->unitId == sBA.unit[1])) {
        const int s = slotOf(u->unitId);
        sBA.squashAt[s] = sBA.frame;
        sBA.squashX[s] = SHAPES[shape][0], sBA.squashY[s] = SHAPES[shape][1];
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baStylish) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    if (sBA.active && u != NULL) {
        teamHostStylish(u->unitId, sBA.move == BA_ENCORE ? 2 : 1, 1);
    }
    return EVT_RETURN_DONE;
}

/* ---- a hit that hurts the one who makes it ends the move: the game's own answer to it takes him, and the other walks home */

USER_FUNC(baWouldCounter) {
    EvtWord* const args = event->args;
    const BattleUnit* const u = unitOf(event, args[0]);
    const BattleUnit* const t = unitOf(event, args[1]);
    evtSetValue(event, args[4], u != NULL && t != NULL && teamHostWouldCounter(u->unitId, t->unitId, (int)evtGetValue(event, args[2]), (const void*)evtGetValue(event, args[3])));
    return EVT_RETURN_DONE;
}
USER_FUNC(baCounter) {
    EvtWord* const args = event->args;
    const BattleUnit* const u = unitOf(event, args[0]);
    const BattleUnit* const t = unitOf(event, args[1]);
    EventEntry* e;
    int other;
    if (!sBA.active || u == NULL || t == NULL ||
        !teamHostWouldCounter(u->unitId, t->unitId, (int)evtGetValue(event, args[2]), (const void*)evtGetValue(event, args[3]))) {
        evtSetValue(event, args[4], 0);
        return EVT_RETURN_DONE;
    }
    other = sBA.unit[!slotOf(u->unitId)];
    finish(" (countered)");
    sBA.countered = u->unitId + 1;
    e = evtEntry(bros_attack_counter_after, 10, 0);
    if (e != NULL) {
        e->unitId = sBA.actor;
        e->lwData[0] = u->unitId;
        e->lwData[1] = other;
        sBA.after = e->eventId;
        if (u->unitId == sBA.actor) {
            teamHostWaitFor(other, e->eventId); /* his own went with this one: the battle waits for it as the other's */
        }
    }
    evtSetValue(event, args[4], 1);
    return EVT_RETURN_DONE;
}
USER_FUNC(baCounterStop) {
    if (sBA.countered == 0) {
        return EVT_RETURN_DONE;
    }
    if (sBA.countered - 1 != sBA.actor) {
        teamHostWaitFor(sBA.actor, sBA.after);
    }
    evtDeleteID(sBA.script);
    return evtCheckID(event->eventId) ? EVT_RETURN_BLOCK : EVT_RETURN_FINISH;
}
USER_FUNC(baCounterWait) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    return (sBA.script != 0 && evtCheckID(sBA.script)) || (u != NULL && u->damageEventId != 0) ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}
USER_FUNC(baHitNote) {
    const BattleUnit* const t = unitOf(event, event->args[0]);
    fprintf(stderr, "[team] hit unit %d: %d damage (%d)\n", t != NULL ? t->unitId : -1, t != NULL ? t->hpDamageTaken : 0, (int)evtGetValue(event, event->args[1]));
    return EVT_RETURN_DONE;
}

/* ---- what is seen */

USER_FUNC(baFreeze) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    if (u != NULL) {
        teamHostFreeze(u->unitId, (int)evtGetValue(event, event->args[1]), evtGetValue(event, event->args[2]) != 0);
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baPillar) {
    EvtWord* const args = event->args;
    const f32 x = (f32)evtGetValue(event, args[0]), y = (f32)evtGetValue(event, args[1]), z = (f32)evtGetValue(event, args[2]);
    const int meter = (int)evtGetValue(event, args[3]);
    if (meter >= 2) {
        teamHostFlame(x, y, z - 8.0f, 1.4f);
        teamHostFlame(x + 6.0f, y, z + 8.0f, 1.1f);
    } else {
        teamHostFlame(x, y, z, meter == 1 ? 1.0f : 0.4f);
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(baZoom) {
    const int z = 230 - 15 * (sBA.goods / 2);
    evtSetValue(event, event->args[0], z < 170 ? 170 : z);
    return EVT_RETURN_DONE;
}
USER_FUNC(baTakePump) {
    const BattleUnit* const u = unitOf(event, event->args[0]);
    const int s = u != NULL ? slotOf(u->unitId) : 0, isOn = u != NULL && sBA.pump[s] > 0 && !sBA.busy[s];
    if (isOn) {
        sBA.pump[s] = 0;
        sBA.busy[s] = 1;
    }
    evtSetValue(event, event->args[1], isOn);
    return EVT_RETURN_DONE;
}
USER_FUNC(baMashOn) {
    evtSetValue(event, event->args[0], sBA.active && sBA.beat[0].armed && sBA.beat[0].kind == BEAT_MASH && !sBA.beat[0].judged);
    return EVT_RETURN_DONE;
}
USER_FUNC(baFlower) {
    sBA.flower = (int)evtGetValue(event, event->args[0]);
    return EVT_RETURN_DONE;
}

/* The ratings are this game's own words, which come and go by themselves. */
USER_FUNC(baRating) {
    EvtWord* const args = event->args;
    const int type = (int)evtGetValue(event, args[0]);
    if (type >= 0 && type <= 6) {
        teamHostRating(type, (f32)evtGetValue(event, args[1]) + 24.0f * sBA.ratingDir, (f32)evtGetValue(event, args[2]) + 50.0f, (f32)evtGetValue(event, args[3]),
                       sBA.slotNext - 1);
        sBA.rated++;
        if (sBA.finale == 2) {
            sBA.finale = 1;
        }
    }
    sBA.slotNext = sBA.ratingDir = 0;
    return EVT_RETURN_DONE;
}
USER_FUNC(baRatingOff) { return EVT_RETURN_DONE; }
USER_FUNC(baRatingFade) { return EVT_RETURN_DONE; }
USER_FUNC(baFinale) {
    sBA.finale = (int)evtGetValue(event, event->args[0]);
    return EVT_RETURN_DONE;
}
USER_FUNC(baRampSlow) {
    sBA.rampSlow = 1;
    return EVT_RETURN_DONE;
}
USER_FUNC(baRatingSide) {
    sBA.ratingSide = (int)evtGetValue(event, event->args[0]);
    return EVT_RETURN_DONE;
}
USER_FUNC(baRatingSpot) {
    EvtWord* const args = event->args;
    const BattleUnit* const u = unitOf(event, args[0]);
    f32 x = u != NULL ? u->position.x : 0.0f, y = u != NULL ? u->position.y + u->height * 0.5f : 0.0f;
    if (sBA.ratingSide >= 3) {
        sBA.slotNext = sBA.ratingSide - 2;
    } else if (sBA.ratingSide) {
        const BattleUnit* const m = unitAt(sBA.unit[0]);
        sBA.ratingDir = m != NULL && m->position.x > x ? -1 : 1;
        x += (f32)sBA.ratingDir * 46.0f;
        y -= 34.0f;
    } else {
        y += 16.0f;
    }
    evtSetValue(event, args[2], (s32)x);
    evtSetValue(event, args[3], (s32)y);
    evtSetValue(event, args[4], u != NULL ? (s32)u->position.z : 0);
    return EVT_RETURN_DONE;
}
USER_FUNC(baPrizeSpot) {
    EvtWord* const args = event->args;
    const BattleUnit* const u = unitOf(event, args[0]);
    f32 x = u != NULL ? u->position.x : 0.0f, y = u != NULL ? u->position.y : 0.0f;
    if (sBA.ratingSide >= 3) {
        sBA.slotNext = sBA.ratingSide - 2;
    } else if (sBA.ratingSide == 2) {
        int s;
        for (s = 0; s < 2; s++) {
            const BattleUnit* const b = unitAt(sBA.unit[s]);
            x = b != NULL && b->position.x > x ? b->position.x : x;
        }
        x += 30.0f, y += 20.0f;
        sBA.ratingDir = 1;
    } else if (sBA.ratingSide) {
        x -= 30.0f, y += 10.0f;
        sBA.ratingDir = -1;
    } else {
        y += 30.0f;
    }
    evtSetValue(event, args[1], (s32)x);
    evtSetValue(event, args[2], (s32)y);
    evtSetValue(event, args[3], u != NULL ? (s32)u->position.z : 0);
    return EVT_RETURN_DONE;
}
/* This game's camera keeps its own limits, and its words their place in the picture. */
USER_FUNC(baKeep) { return EVT_RETURN_DONE; }
USER_FUNC(baFrameNote) { return EVT_RETURN_DONE; }
USER_FUNC(baCamLive) { return EVT_RETURN_DONE; }
USER_FUNC(baCamNote) { return EVT_RETURN_DONE; }
USER_FUNC(baHomeInView) {
    int s, isIn = 1;
    for (s = 0; s < 2; s++) {
        const BattleUnit* const u = unitAt(sBA.unit[s]);
        if (u != NULL && (!teamHostIsInView(u->homePosition.x, u->homePosition.y + 20.0f, u->homePosition.z) ||
                          !teamHostIsInView(u->position.x, u->position.y + 20.0f, u->position.z))) {
            isIn = 0;
        }
    }
    evtSetValue(event, event->args[0], isIn);
    return EVT_RETURN_DONE;
}

/* ---- the presses */

static void judgeHere(int s) {
    Beat* const b = &sBA.beat[s];
    const int t = b->mark, f = sBA.frame, d = f < t ? t - f : f - t;
    if (!b->armed || b->judged) {
        return;
    }
    if (b->automatic) {
        if (b->kind == BEAT_MASH && f < t && (f - b->start) % 8 == 0) {
            sBA.pump[((f - b->start) / 8) & 1]++;
            b->presses += 2;
        }
        if (b->kind == BEAT_HOLD && b->heldFrom < 0) {
            b->heldFrom = f;
        }
        if (f >= t) {
            b->judged = 1, b->result = 2, b->shownTill = f + 12;
        }
        return;
    }
    if (b->kind == BEAT_MASH) {
        const int less = teamHostGetAssist() == 1 ? 2 : 3;
        b->presses += sBA.press[0] + sBA.press[1];
        sBA.pump[0] += sBA.press[0];
        sBA.pump[1] += sBA.press[1];
        if (f >= t) {
            b->judged = 1, b->shownTill = f + 20;
            b->result = b->presses >= MASH_PERFECT * less / 3 ? 2 : b->presses >= MASH_GOOD * less / 3;
        }
    } else if (b->kind == BEAT_HOLD) {
        if (teamHostIsHeld(s)) {
            if (b->heldFrom < 0) {
                b->heldFrom = f;
            }
            if (f > t + b->window) {
                b->judged = 1, b->result = 0, b->shownTill = f + 12;
            }
        } else if (b->heldFrom >= 0) {
            b->judged = 1, b->shownTill = f + 12;
            b->result = f < t ? 0 : f - t <= b->perfect ? 2 : f - t <= b->window;
        } else if (f > t + b->window) {
            b->judged = 1, b->result = 0, b->shownTill = f;
        }
    } else if (sBA.press[s] && f >= t - b->window - EARLY && (f - b->start >= ARM_GRACE || f >= t - b->window)) {
        b->judged = 1, b->pressedAt = f;
        b->result = f < t - b->window ? 0 : d <= b->perfect ? 2 : f <= t + b->late;
        b->shownTill = (f > t ? f : t) + 12;
    } else if (f > t + b->late) {
        b->judged = 1, b->result = 0, b->shownTill = f;
    }
}
/* A beat of a shared battle: played here as ever by whose half it is, but it only counts once the leader's game has said so. */
static void judge(int s) {
    Beat* const b = &sBA.beat[s];
    const int isMash = b->kind == BEAT_MASH, less = teamHostGetAssist() == 1 ? 2 : 3;
    const int whose = isMash && teamHostWhose(0) == 2 ? teamHostWhose(1) : teamHostWhose(s);
    int result;
    if (whose == 0) {
        if (b->armed && b->told) {
            b->judged = 1; /* the others are gone: this game's own word is left */
        }
        judgeHere(s);
        return;
    }
    if (!b->armed || b->judged) {
        return;
    }
    if (whose == 1 && !b->told) {
        judgeHere(s);
        if (b->judged) {
            b->judged = 0, b->told = 1;
            teamHostTellBeat(b->key, b->result, b->automatic && isMash ? MASH_PERFECT : b->presses);
        }
    }
    if (teamHostTakeBeat(b->key, isMash ? -1 : s, MASH_GOOD * less / 3, MASH_PERFECT * less / 3, &result)) {
        b->judged = 1, b->result = result;
        b->shownTill = (sBA.frame > b->mark ? sBA.frame : b->mark) + (isMash ? 20 : 12);
    }
}
static void squashFrame(void) {
    int s;
    for (s = 0; s < 2; s++) {
        BattleUnit* const u = unitAt(sBA.unit[s]);
        const int age = sBA.frame - sBA.squashAt[s];
        f32 k = 1.0f - (f32)age / 8.0f;
        if (sBA.squashAt[s] < 0 || u == NULL) {
            continue;
        }
        k = age >= 8 ? 0.0f : k * k * (3.0f - 2.0f * k);
        u->scale.x = sBA.scale0[s].x * (1.0f + (sBA.squashX[s] - 1.0f) * k);
        u->scale.y = sBA.scale0[s].y * (1.0f + (sBA.squashY[s] - 1.0f) * k);
        u->scale.z = sBA.scale0[s].z * (1.0f + (sBA.squashX[s] - 1.0f) * k);
        if (age >= 8) {
            sBA.squashAt[s] = -1;
        }
    }
}
USER_FUNC(baTick) {
    int s;
    if (!sBA.active) {
        return EVT_RETURN_DONE;
    }
    for (s = 0; s < 2; s++) {
        sBA.press[s] = teamHostTakePress(s);
    }
    for (s = 0; s < 2; s++) {
        const Beat* const b = &sBA.beat[s];
        const int wasJudged = b->judged || b->told;
        judge(s);
        if ((b->judged || b->told) && !wasJudged && !b->automatic && teamHostWhose(s) != 2) {
            const int isTimed = b->kind == BEAT_TIMED || b->kind == BEAT_STYLISH;
            teamHostJudged(s, isTimed, b->window + b->late + 1, b->pressedAt < 0 ? -99 : b->pressedAt - (b->mark - b->window), b->result);
        }
    }
    squashFrame();
    underFrame(0);
    sBA.frame++;
    return EVT_RETURN_BLOCK;
}

/* Every duo move: the target, the cost, the other's move; the move's own script with the ticker beside it; both home. */
static EVT_BEGIN(duo_team_event)
    SET_VALUE(LW(14), BTL_UNIT_MARIO)
    SET_VALUE(LW(15), BTL_UNIT_PARTNER)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_AttackDeclare, BTL_UNIT_SELF, LW(3), LW(4))
    CALL(btlevtcmd_WaitGuardMove)
    CALL(duoTeamBegin, LW(12), LW(14), LW(15), LW(8))
    IF_INT_EQUAL(LW(8), 0)
        SET_VALUE(LW(14), BTL_UNIT_MARIO)
        SET_VALUE(LW(15), BTL_UNIT_PARTNER)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_StopWaitEvent, LW(14))
    CALL(btlevtcmd_StopWaitEvent, LW(15))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, LW(14), 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    BEGIN_SIBLING_EVENT
        CALL(baTick)
    END_SIBLING_EVENT
    CALL_CHILD(LW(8))
    CALL(baWaitIdle, -1)
    CALL(baRatingFade)
    CALL(baHomeInView, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        CALL_CHILD(ba_home_cam)
    END_IF
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_walk_home)
    END_SIBLING_EVENT
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_walk_home)
    CALL(baWaitIdle, -1)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(baEnd)
    CALL(btlevtcmd_ResetFaceDirection, LW(14))
    CALL(btlevtcmd_ResetFaceDirection, LW(15))
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, LW(14))
    CALL(btlevtcmd_StartWaitEvent, LW(15))
    RETURN
EVT_END()

/* ---------------------------------------------------------------- what this game asks */

const void* teamMoveWeapon(int move) { return build(move) ? &sHeader[move] : NULL; }
const char* teamMoveKey(int move) { return move < 0 || move >= TEAM_MOVES ? "?" : move < TEAM_BROS ? BROS[move].key : DUOS[move - TEAM_BROS].key; }
int teamMoveNeed(int move, int isOther) {
    if (move < TEAM_BROS) {
        return BROS[move].need[isOther != 0];
    }
    return isOther ? NEED_NONE : DUOS[move - TEAM_BROS].isHammer ? NEED_HAMMER : NEED_JUMP;
}
int teamMoveStars(int move) { return move < TEAM_BROS ? BROS[move].stars : 0; }
int teamMoveParty(int move, int* rank) {
    *rank = move < TEAM_BROS ? 0 : DUOS[move - TEAM_BROS].rank;
    return move < TEAM_BROS ? 0 : DUOS[move - TEAM_BROS].party;
}
int teamMoveCost(int move) { return move < TEAM_BROS ? BROS[move].fp : DUOS[move - TEAM_BROS].fp; }
int teamMoveOf(const void* weapon) {
    int i;
    for (i = 0; i < TEAM_MOVES; i++) {
        if (weapon == &sHeader[i]) {
            return i;
        }
    }
    return -1;
}
int teamMoveNow(void) { return sBA.active ? sBA.move : -1; }
void teamMoveCut(int unit) {
    if (sBA.active && (unit < 0 || unit == sBA.actor)) {
        finish(" (cut short)");
    }
    if (unit < 0) {
        memset(&sBA, 0, sizeof(sBA));
        sDark = 0;
    }
}

int teamGetCue(int slot, TeamCue* cue) {
    const Beat* const b = &sBA.beat[slot];
    const int lead = b->mark - sBA.frame, least = teamHostGetAssist() == 1 ? 2 : 3;
    memset(cue, 0, sizeof(*cue));
    if (!sBA.active || (!b->armed && sBA.frame >= b->shownTill) || (b->kind != BEAT_HOLD && b->kind != BEAT_MASH && lead > SHOW)) {
        return 0;
    }
    cue->unit = sBA.unit[slot];
    cue->kind = b->kind == BEAT_MASH ? TEAM_CUE_MASH : b->kind == BEAT_HOLD ? TEAM_CUE_HOLD : TEAM_CUE_PRESS;
    cue->isJudged = b->judged || b->told, cue->result = b->result;
    cue->isHeld = b->heldFrom >= 0 && !cue->isJudged;
    cue->isDue = !cue->isJudged && (b->kind == BEAT_HOLD ? sBA.frame >= b->mark : b->kind == BEAT_MASH || lead <= b->window);
    cue->lead = lead <= b->window ? 0.0f : (f32)(lead - b->window) / (f32)SHOW;
    if (b->kind == BEAT_MASH) {
        cue->fill = (f32)b->presses / (f32)(MASH_PERFECT * least / 3);
    } else if (b->kind == BEAT_HOLD && b->heldFrom >= 0) {
        cue->fill = b->judged && b->result >= 1 ? 1.0f : (f32)(sBA.frame - b->heldFrom) / (f32)(b->mark - b->heldFrom > 0 ? b->mark - b->heldFrom : 1);
    }
    cue->fill = cue->fill > 1.0f ? 1.0f : cue->fill;
    return 1;
}
int teamHasFlower(void) { return sBA.active && sBA.flower; }
void teamSetDark(int isOn) { sDark = isOn; }
float teamGetDark(void) {
    sDarkness += sDark ? 8.0f : -8.0f;
    sDarkness = sDarkness < 0.0f ? 0.0f : sDarkness > 130.0f ? 130.0f : sDarkness;
    return sDarkness;
}
