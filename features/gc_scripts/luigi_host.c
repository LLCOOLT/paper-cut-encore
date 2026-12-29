/* The battle moves of Luigi's partners: Paper Cut's own scripts for them (extern/paper_cut/src/common/luigi_moves, one file each here), with
 * what they ask of the game around them. */
#include "luigi_host.h"
#include "pixl_host.h"
#include "port/postgame_extra.h"

#include "../../extern/paper_cut/src/common/luigi_moves/trips.inc"

BattleUnitKindPart gcNoParts[1];
BattleUnitKind gcNoUnit = {.parts = gcNoParts, .numParts = 1};
BattleWeapon gcNoWeapon;
BattleWeapon ItemWeaponData_Attiike_Shisshi; /* the Fright Mask: all foes, and no damage */

/* ---- scripts and functions of the units that this game has itself */

#define NO_SCRIPT(name)  \
    EVT_BEGIN(name)      \
        RETURN           \
    EVT_END()
NO_SCRIPT(gcNoScript)
NO_SCRIPT(btldefaultevt_Confuse)
NO_SCRIPT(btldefaultevt_Damage)
NO_SCRIPT(btldefaultevt_Dummy)
NO_SCRIPT(btldefaultevt_avoid_counter_event)
NO_SCRIPT(portSlFriendAudienceAttack)

#define NOTHING(name)       \
    USER_FUNC(name) {       \
        (void)event;        \
        (void)isFirstCall;  \
        return EVT_RETURN_DONE; \
    }
NOTHING(btlevtcmd_AnimeSetPoseTable)
NOTHING(btlevtcmd_AnimeWaitPlayComplete)
NOTHING(btlevtcmd_SetEventAttack)
NOTHING(btlevtcmd_SetEventConfusion)
NOTHING(btlevtcmd_SetEventDamage)
NOTHING(btlevtcmd_SetEventEntry)
NOTHING(btlevtcmd_SetEventWait)
NOTHING(btlevtcmd_SetJumpSound)
NOTHING(btlevtcmd_SetRunSound)
NOTHING(btlevtcmd_SetWalkSound)
NOTHING(btlevtcmd_SetStayPose)
NOTHING(btlevtcmd_SetTalkPose)
NOTHING(btlevtcmd_ResultACDefence)
NOTHING(evt_eff_fukidashi)
NOTHING(evt_map_blend_off)
NOTHING(evt_map_set_blend)
NOTHING(evt_snd_sfx_pit)
NOTHING(evt_snd_sfx_vol)

static BattleUnit* unitOf(EventEntry* event, EvtWord id) {
    return BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, evtGetValue(event, id)));
}
USER_FUNC(btlevtcmd_GetHp) {
    BattleUnit* const unit = unitOf(event, event->args[0]);
    (void)isFirstCall;
    if (unit != NULL) {
        evtSetValue(event, event->args[1], unit->currentHp);
    }
    return EVT_RETURN_DONE;
}
USER_FUNC(btlevtcmd_GetStatusMg) {
    BattleUnit* const unit = unitOf(event, event->args[0]);
    (void)isFirstCall;
    evtSetFloat(event, event->args[1], unit != NULL && unit->sizeMultiplier > 0.0f ? unit->sizeMultiplier : 1.0f);
    return EVT_RETURN_DONE;
}
USER_FUNC(btlevtcmd_WaitEventEnd) {
    (void)isFirstCall;
    return gcEventIsRunning(evtGetValue(event, event->args[0])) ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}
USER_FUNC(btlevtcmd_ftof) {
    (void)isFirstCall;
    evtSetValue(event, event->args[1], evtGetValue(event, event->args[0]));
    return EVT_RETURN_DONE;
}
USER_FUNC(btlevtcmd_ftomsec) {
    (void)isFirstCall;
    evtSetValue(event, event->args[1], evtGetValue(event, event->args[0]) * 1000 / 60);
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_sub_random) {
    (void)isFirstCall;
    evtSetValue(event, event->args[1], rand() % (evtGetValue(event, event->args[0]) + 1));
    return EVT_RETURN_DONE;
}
/* The Stylish press: from the first frame to the second one, over after the third; one before that by the fourth fails. */
USER_FUNC(btlevtcmd_ACRStart) {
    BattleUnit* const unit = unitOf(event, event->args[0]);
    (void)isFirstCall;
    if (unit != NULL) {
        pm64HostStylishStart(unit->unitId, evtGetValue(event, event->args[1]), evtGetValue(event, event->args[2]),
                             evtGetValue(event, event->args[3]), evtGetValue(event, event->args[4]));
    }
    return EVT_RETURN_DONE;
}

/* ---- effects */

EffectEntry* gcFireSpark(float x, float y, float z, float scale) {
    pm64HostEffect("Eff_CMN_GEN_Hit_Fire", x, y, z, scale);
    return NULL;
}
EffectEntry* gcSpikeFlash(float x, float y, float z) {
    pm64HostEffect("Eff_CMN_GEN_Hit_Toge", x, y, z, 1.0f);
    return NULL;
}

/* ---- words */

const char* gcLuigiText(const char* text) {
    pixlHostSetText("sl_read_now", text);
    return "sl_read_now";
}

/* ---- what this game asks */

extern const LuigiMoves gLuigiBlooey, gLuigiJerry, gLuigiTorque, gLuigiHayzee, gLuigiScreamy, gLuigiPatty;
static const LuigiMoves* const PARTNERS[] = {&gLuigiBlooey, &gLuigiJerry, &gLuigiTorque, &gLuigiHayzee, &gLuigiScreamy, &gLuigiPatty};
#define COUNT 6

const void* luigiMoveWeapon(int number, int index, const char** tag, int* rank) {
    static int sIsMade;
    const LuigiMoves* const one = number >= 1 && number <= COUNT ? PARTNERS[number - 1] : NULL;
    if (one == NULL || index < 0 || index > 3 || !gcPartnerWeapons()) {
        return NULL;
    }
    if (!sIsMade) {
        int i;
        sIsMade = 1;
        ItemWeaponData_Attiike_Shisshi = partyWeapon_VivianMagicalPowder;
        ItemWeaponData_Attiike_Shisshi.hpDamageFn = NULL;
        memset(ItemWeaponData_Attiike_Shisshi.hpDamageWork, 0, sizeof(ItemWeaponData_Attiike_Shisshi.hpDamageWork));
        ItemWeaponData_Attiike_Shisshi.element = 0;
        ItemWeaponData_Attiike_Shisshi.burnChance = 0;
        ItemWeaponData_Attiike_Shisshi.burnTime = 0;
        ItemWeaponData_Attiike_Shisshi.damagePattern = 0;
        ItemWeaponData_Attiike_Shisshi.counterResistFlags = COUNTER_RESIST_ALL;
        for (i = 0; i < COUNT; i++) {
            const char* const* word;
            PARTNERS[i]->make();
            for (word = PARTNERS[i]->words; word[0] != NULL; word += 2) {
                /* (this game's boxes for a move and for its command have two lines) */
                const char* const text = luigiHostTranslate(strcmp(word[0], "sl_je_short_ac") != 0 ? word[1]
                    : "Press <icon PAD_A 0.6 1 2 6> over and over to\nfill the gauge before time\nruns out!"); /* (no stick to turn) */
                const size_t length = strlen(word[0]);
                const int isHelp = length > 3 && strcmp(word[0] + length - 3, "_ac") == 0;
                const int isAbout = length > 2 && strcmp(word[0] + length - 2, "_h") == 0;
                pixlHostSetText(word[0], isHelp || isAbout ? portGameLayout(text, isHelp ? 44 : 38, 0) : text);
            }
        }
    }
    *tag = one->weapons[index]->name;
    *rank = one->ranks[index];
    return one->weapons[index];
}

const void* luigiFirstStrike(int number) {
    const char* tag;
    int rank;
    return luigiMoveWeapon(number, 0, &tag, &rank) != NULL ? PARTNERS[number - 1]->first : NULL; /* (which makes them first) */
}

int luigiPoseKind(int number, const char* name) {
    const LuigiMoves* const one = number >= 1 && number <= COUNT ? PARTNERS[number - 1] : NULL;
    int i;
    if (one == NULL || name == NULL) {
        return BTL_POSE_STAY;
    }
    for (i = one->poseCount - 1; i >= 0; i--) {
        if (one->poses[i].poseName != NULL && strcmp(one->poses[i].poseName, name) == 0 && one->poses[i].poseType >= 28) {
            return one->poses[i].poseType;
        }
    }
    switch (name[0]) {
    case 'S': case 'Z': return BTL_POSE_STAY;
    case 'W': return BTL_POSE_WALK;
    case 'R': return BTL_POSE_RUN;
    case 'J': return 49;
    case 'T': return BTL_POSE_TALK;
    case 'D': case 'X': case 'N': return BTL_POSE_DAMAGE;
    case 'G': return BTL_POSE_DEFEND;
    case 'O': case 'Y': return -2;
    default: return -1;
    }
}

/* ---- the GameCube game's functions that the moves ask and no other file here has */

int luigiHostGetCrowd(void);

PouchData* pouchGetPtr(void) {
    static PouchData sPouch;
    int place;
    for (place = 1; place <= 7; place++) {
        sPouch.partyData[place].attackLevel = (s16)pm64HostRank(place);
    }
    return &sPouch;
}
s32 BtlUnit_GetHeight(BattleUnit* unit) { return unit->height; }
s32 BattleAudience_GetAudienceNum(void) { return luigiHostGetCrowd(); }
int portSlBossBattle(void) { return 0; } /* (the statue's fight isn't one of this game's) */
