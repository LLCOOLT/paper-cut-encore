/* The battle moves of Paper Mario 64's partners: Paper Cut's own scripts for them (extern/paper_cut/src/common/pm64_moves) with what they
 * ask of the game around them. Effects and sounds are this game's, the commands too. */
#include "gc.h"
#include "pm64_host.h"

#include "battle/battle.h"
#include "battle/battle_ac.h"
#include "battle/battle_acrobat.h"
#include "battle/battle_damage.h"
#include "battle/battle_event_cmd.h"
#include "battle/battle_event_default.h"
#include "battle/battle_mario.h"
#include "battle/battle_monosiri.h"
#include "battle/battle_pad.h"
#include "battle/battle_seq_command.h"
#include "battle/battle_sub.h"
#include "battle/battle_unit.h"
#include "battle/battle_weapon_power.h"
#include "driver/effdrv.h"
#include "eff/eff_charge.h"
#include "eff/eff_kemu_test.h"
#include "eff/eff_spark.h"
#include "eff/eff_splash.h"
#include "eff/n64/eff_akari_charge_n64.h"
#include "eff/n64/eff_akari_sflush_n64.h"
#include "eff/n64/eff_bomb_n64.h"
#include "eff/n64/eff_confetti_n64.h"
#include "eff/n64/eff_flame_n64.h"
#include "eff/n64/eff_guruguru_n64.h"
#include "eff/n64/eff_kumokumo_chip_n64.h"
#include "eff/n64/eff_kumokumo_n64.h"
#include "eff/n64/eff_lensflare_n64.h"
#include "eff/n64/eff_opuku_jetw_n64.h"
#include "eff/n64/eff_opuku_jetwrain_n64.h"
#include "eff/n64/eff_opuku_wcurtain_n64.h"
#include "eff/n64/eff_opuku_wgun_n64.h"
#include "eff/n64/eff_opuku_wprotect_n64.h"
#include "eff/n64/eff_pokopi_thunder_n64.h"
#include "eff/n64/eff_shock_n64.h"
#include "eff/n64/eff_stardust_n64.h"
#include "eff/n64/eff_thunder_n64.h"
#include "eff/n64/eff_water_damage_n64.h"
#include "eff/n64/eff_whirlwind_n64.h"
#include "evt/evt_audience.h"
#include "evt/evt_cmd.h"
#include "evt/evt_snd.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "system.h"
#include "port/pm64.h"
#include "port/pm64_front.h"
#include "port/pm64_partner_rows.h"
#include "port/pm64_text.h"
#include "port/settings.h"
#include "port/tr.h"
#include "unit/party/unit_party_vivian.h"

#define kWho gPm64PartnerWho
#define portMemberOfPm64(p) (p)
#define portMemberRank(p) pm64HostRank(kWho[p].host)
#define portGameplus(key) 0 /* (this game's commands have their own ease) */
#define portDiscoverReady(key) ((void)0)
#define portDiscoverUsed(key) ((void)0)
#define portAcAttackAuto(unit) 0
#define portPm64MoveWorn(i) 0

/* ---------------------------------------------------------------- the weapons of the partners whose places they take */

#define HOSTS(X)                                                                                                  \
    X(ChristineNormalAttack, "PKR_NORMAL_JUMP") X(ChristineMonosiri, "PKR_MONOSIRI")                              \
    X(ChristineRenzokuAttack, "PKR_RENZOKU_ZUTSUKI") X(ChristineKiss, "PKR_KISS")                                 \
    X(NokotarouKouraAttack, "PNK_NORMAL_ATTACK") X(NokotarouSyubibinKoura, "PNK_SYUBIBIN_KOURA")                  \
    X(NokotarouFirstAttack, "PNK_FIRST_ATTACK") X(SandersFirstAttack, "PBM_FIRST")                                 \
    X(NokotarouKouraGuard, "PNK_LV2") X(NokotarouTsuranukiKoura, "PNK_LV3_TSURANUKI")                             \
    X(SandersNormalAttack, "PBM_NORMAL") X(SandersTimeBombSet, "PBM_LV1") X(SandersCounterSet, "PBM_LV2")         \
    X(SandersSuperBombAttack, "PBM_LV3") X(YoshiNormalAttack, "PYS_NORMAL") X(YoshiNomikomi_Shot, "PYS_LV1_SHOT") \
    X(YoshiEggAttack_Minimini, "PYS_LV2_MINIMINI") X(YoshiCallGuard, "PYS_LV3") X(ClaudaNormalAttack, "PWD_NORMAL") \
    X(ClaudaBreathAttack, "PWD_LV1") X(ClaudaPredationAttack, "PWD_LV2") X(ClaudaKumogakureAttack, "PWD_LV3_KUMO") \
    X(VivianNormalAttack, "PTR_NORMAL") X(VivianShadowGuard, "PTR_LV1") X(VivianMagicalPowder, "PTR_LV2")         \
    X(VivianCharmKissAttack, "PTR_LV3") X(ChuchurinaNormalAttackLeft, "PCR_NORMAL_L")                             \
    X(ChuchurinaNormalAttackRight, "PCR_NORMAL_R") X(ChuchurinaNormalAttackLeftLast, "PCR_NORMAL_L")              \
    X(ChuchurinaNormalAttackRightLast, "PCR_NORMAL_R") X(ChuchurinaItemSteal, "PCR_STEAL")                        \
    X(ChuchurinaMadowaseAttack, "PCR_MADOWASE") X(ChuchurinaKiss, "PCR_KISS")
#define X(weapon, name) BattleWeapon partyWeapon_##weapon;
HOSTS(X)
#undef X
void gcSetWeapon(const GcWeapon* from, BattleWeapon* weapon); /* units.c */

static int readHosts(void) {
    static int sIsRead;
    GcWeapon weapon;
    if (sIsRead) {
        return 1;
    }
    if (!pm64HostGetWeapon("PKR_NORMAL_JUMP", &weapon)) {
        return 0; /* (the game's tables aren't there yet) */
    }
#define X(weapon_, name)                               \
    if (pm64HostGetWeapon(name, &weapon)) {            \
        gcSetWeapon(&weapon, &partyWeapon_##weapon_);  \
    }
    HOSTS(X)
#undef X
    sIsRead = 1;
    return 1;
}
int gcPartnerWeapons(void) { return readHosts(); }

/* ---------------------------------------------------------------- effects */

/* The scripts hold on to an effect by its entry, and move some of them by what lies in its work: an entry stands for each of this game's
 * that they made. */
#define EFFECTS 64
typedef struct {
    EffectEntry entry;
    int host;
    double until; /* when it is stopped; 0: when it is asked to go */
    f32* follows; /* where its place lies in its work, for one that the scripts move */
    f32 lift;
    char work[1024];
} Shown;
static Shown sEffects[EFFECTS];

static EffectEntry* show(const char* type, const char* name, float x, float y, float z, float scale, int frames) {
    static int sNext;
    Shown* shown = NULL;
    int i;
    for (i = 0; i < EFFECTS && shown == NULL; i++) {
        Shown* const one = &sEffects[(sNext + i) % EFFECTS];
        if (one->entry.flags == 0) {
            shown = one;
            sNext = (sNext + i + 1) % EFFECTS;
        }
    }
    if (shown == NULL) {
        return NULL;
    }
    memset(shown, 0, sizeof(*shown));
    shown->host = name != NULL ? pm64HostEffect(name, x, y, z, scale) : 0;
    shown->until = frames > 0 ? gcHostTime() + frames : 0.0;
    shown->entry.flags = EFFECT_FLAG_IN_USE;
    shown->entry.inBattle = 1;
    shown->entry.type = type;
    shown->entry.userdata = shown->work;
    return &shown->entry;
}
void effSoftDelete(EffectEntry* effect) {
    Shown* const shown = (Shown*)effect;
    if (effect != NULL && effect->flags != 0) {
        pm64HostEffectStop(shown->host);
        effect->flags = 0;
    }
}
static void stepEffects(void) {
    int i;
    for (i = 0; i < EFFECTS; i++) {
        Shown* const shown = &sEffects[i];
        if (shown->entry.flags == 0) {
            continue;
        }
        if (_battleWorkPointer == NULL) {
            shown->entry.flags = 0; /* (this game has let them go with the battle) */
        } else if (shown->until != 0.0 && gcHostTime() >= shown->until) {
            effSoftDelete(&shown->entry);
        } else if (shown->follows != NULL) {
            pm64HostEffectMove(shown->host, shown->follows[0], shown->follows[1] + shown->lift, shown->follows[2]);
        }
    }
}
static EffectEntry* follow(EffectEntry* effect, f32* place, float lift) {
    if (effect != NULL) {
        ((Shown*)effect)->follows = place;
        ((Shown*)effect)->lift = lift;
    }
    return effect;
}

EffectEntry* effChargeEntry(s32 type, s32 duration, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("Charge", "Eff_CMN_BTL_Charge", x, y, z, scale, duration);
}
EffectEntry* effSparkEntry(s32 type, f32 x, f32 y, f32 z) {
    (void)type;
    return show("Spark", "Eff_CMN_BTL_Condition_Spark", x, y, z, 1.0f, 0);
}
EffectEntry* effKemuTestEntry(s32 type, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("KemuTest", "Eff_chNACY_FLD_Smoke", x, y, z, scale, 60);
}
EffectEntry* effSplashEntry(s32 type, f32 x, f32 y, f32 z, f32 size) {
    (void)type;
    return show("Splash", "Eff_CMN_FLD_Water_Jump", x, y, z, size, 60);
}
EffectEntry* effAkariChargeN64Entry(s32 type, s32 lifetime, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("AkariChargeN64", "Eff_CMN_BTL_Condition_Charge", x, y, z, scale, lifetime);
}
EffectEntry* effAkariSflushN64Entry(s32 type, s32 lifetime, f32 x, f32 y, f32 z, f32 size) {
    (void)type;
    return show("AkariSflushN64", "Eff_CMN_BTL_Shockwave", x, y, z, size * 0.5f, lifetime);
}
EffectEntry* effBombN64Entry(s32 type, f32 x, f32 y, f32 z) {
    /* (small, big, huge) */
    return show("BombN64", "Eff_chBOMB_BTL_Bakuhatu_Hit", x, y, z, type == 0 ? 0.7f : type == 1 ? 1.0f : 1.6f, 90);
}
EffectEntry* effConfettiN64Entry(s32 type, s32 life, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("ConfettiN64", "Eff_CMN_BTL_Confetti", x, y, z, scale, life > 60 ? life : 60);
}
EffectEntry* effFlameN64Entry(s32 type, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("FlameN64", "Eff_CMN_BTL_Hit_Fire", x, y, z, scale, 0);
}
EffectEntry* effGuruguruN64Entry(s32 type, s32 num, f32 x, f32 y, f32 z, f32 radius) {
    (void)type, (void)num, (void)radius;
    return show("GuruguruN64", "Eff_CMN_BTL_Condition_Round", x, y, z, 1.0f, 90);
}
EffectEntry* effKumokumoChipN64Entry(s32 type, f32 x, f32 y, f32 z, f32 tx, f32 ty, f32 tz, f32 speed, f32 scale) {
    (void)type, (void)ty, (void)tz;
    /* (a cloud across the stage: this game's puffs stay where they rise, so it shows somewhere on the way) */
    const f32 t = (f32)(irand(100)) / 100.0f;
    return show("KumokumoChipN64", "Eff_chNACY_FLD_Smoke", x + (tx - x) * t, y + (ty - y) * t, z, scale, speed > 0.0f ? 40 : 0);
}
EffectEntry* effKumokumoN64Entry(s32 type, s32 time, f32 x, f32 y, f32 z, f32 rot, f32 unused, f32 scale) {
    EffectEntry* const effect = show("KumokumoN64", "Eff_chCLDA_BTL_Windbreath_Exhale", x, y, z, scale, time);
    (void)type, (void)rot, (void)unused;
    if (effect != NULL) {
        EffKumokumoN64Particle* const work = effect->userdata;
        work->x = x, work->y = y, work->z = z;
        follow(effect, &work->x, 0.0f);
    }
    return effect;
}
EffectEntry* effLensflareN64Entry(s32 type, s32 lifetime, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("LensflareN64", "Eff_CMN_GEN_Star_Hit", x, y, z, scale, lifetime);
}
EffectEntry* effOpukuJetwN64Entry(s32 type, s32 lifetime, f32 x, f32 y, f32 z, f32 scale) {
    EffectEntry* const effect = show("OpukuJetwN64", "Eff_CMN_FLD_Landing_WaterRunning", x, y, z, scale * 2.0f, lifetime);
    (void)type;
    if (effect != NULL) {
        EffOpukuJetwN64Work* const work = effect->userdata;
        work->position.x = x, work->position.y = y, work->position.z = z;
        follow(effect, &work->position.x, 0.0f);
    }
    return effect;
}
EffectEntry* effOpukuJetwrainN64Entry(s32 type, f32 x, f32 y, f32 z, f32 scale, s32 lifetime) {
    (void)type;
    return show("OpukuJetwrainN64", "Eff_CMN_FLD_Water_Drop", x, y, z, scale * 2.0f, lifetime);
}
EffectEntry* effOpukuWcurtainN64Entry(s32 type, s32 lifetime, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("OpukuWcurtainN64", "Eff_CMN_FLD_Water_Jump", x, y, z, scale * 1.5f, lifetime);
}
EffectEntry* effOpukuWgunN64Entry(s32 type, s32 lifetime, f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2, f32 scale) {
    /* (a jet from one to the other: drops all along the way) */
    int i;
    for (i = 0; i < 7; i++) {
        const f32 t = (f32)i / 7.0f;
        show("OpukuWgunN64", "Eff_CMN_FLD_Landing_WaterRunning", x1 + (x2 - x1) * t, y1 + (y2 - y1) * t, z1 + (z2 - z1) * t, scale, lifetime);
    }
    (void)type;
    return show("OpukuWgunN64", "Eff_CMN_FLD_Water_Jump", x2, y2, z2, scale, lifetime);
}
EffectEntry* effOpukuWprotectN64Entry(s32 type, s32 lifetime, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    show("OpukuWprotectN64", "Eff_CMN_FLD_Landing_Water", x, y, z, scale, lifetime);
    return show("OpukuWprotectN64", "Eff_CMN_FLD_Water_Jump", x, y, z, scale * 1.5f, lifetime);
}
EffectEntry* effPokopiThunderN64Entry(s32 type, s32 duration, f32 x, f32 y, f32 z, f32 x2, f32 y2, f32 z2, f32 scale) {
    int i;
    for (i = 1; i < 5; i++) {
        const f32 t = (f32)i / 5.0f;
        show("PokopiThunderN64", "Eff_CMN_BTL_Condition_Spark", x + (x2 - x) * t, y + (y2 - y) * t, z + (z2 - z) * t, scale, duration);
    }
    (void)type;
    return show("PokopiThunderN64", "Eff_CMN_BTL_Hit_Thunder", x2, y2, z2, scale, duration);
}
EffectEntry* effShockN64Entry(s32 type, f32 x, f32 y, f32 z, f32 a, f32 b) {
    (void)type, (void)a, (void)b;
    return show("ShockN64", "Eff_CMN_BTL_Hit_Thunder", x, y, z, 1.0f, 60);
}
EffectEntry* effStardustN64Entry(s32 type, f32 x, f32 y, f32 z, f32 a) {
    (void)type, (void)a;
    return show("StardustN64", "Eff_CMN_BTL_Kirakira", x, y, z, 1.0f, 60);
}
EffectEntry* effThunderN64Entry(s32 type, f32 x, f32 y, f32 z, f32 a, f32 b) {
    (void)type, (void)a, (void)b;
    return show("ThunderN64", "Eff_CMN_BTL_Hit_Thunder", x, y, z, 1.5f, 60);
}
EffectEntry* effWaterDamageN64Entry(s32 type, s32 lifetime, f32 x, f32 y, f32 z, f32 scale) {
    (void)type;
    return show("WaterDamageN64", "Eff_CMN_FLD_Water_Jump", x, y, z, scale, lifetime);
}
EffectEntry* effWhirlwindN64Entry(s32 type, MarioWork* target, f32 scale, s32 life) {
    (void)type, (void)target;
    EffectEntry* const effect = show("WhirlwindN64", "Eff_CMN_BTL_Condition_Fast", 0.0f, -1000.0f, 0.0f, scale, life);
    if (effect != NULL) {
        follow(effect, &((EffWhirlwindN64Work*)effect->userdata)->position.x, 0.0f);
    }
    return effect;
}

/* ---------------------------------------------------------------- the rest of the game */

s32 psndSFXOn(const char* name) {
    pm64HostSound(name);
    return 0;
}
void psndSFXOff(s32 id) {
    (void)id;
}
s32 BattlePadCheckNow(s32 mask) {
    return pm64HostIsHeld((unsigned)mask);
}
s32 BattleActionCommandGetDifficulty(BattleWork* work) {
    (void)work;
    return pm64HostGetDifficulty();
}
void BtlUnit_GetHitPos(BattleUnit* unit, BattleUnitPart* part, f32* x, f32* y, f32* z) {
    float place[3];
    pm64HostGetHitPosition(unit->unitId, part != NULL ? part->kindPartParams->partNum : -1, place);
    *x = place[0], *y = place[1], *z = place[2];
}
void BtlUnit_GetRotate(BattleUnit* unit, f32* x, f32* y, f32* z) {
    *x = unit->rotation.x, *y = unit->rotation.y, *z = unit->rotation.z;
}
void BtlUnit_AddRotate(BattleUnit* unit, f32 x, f32 y, f32 z) {
    unit->rotation.x += x, unit->rotation.y += y, unit->rotation.z += z;
}
void BtlUnit_SetRotateOffset(BattleUnit* unit, f32 x, f32 y, f32 z) {
    unit->rotationOffset.x = x, unit->rotationOffset.y = y, unit->rotationOffset.z = z;
}
void BtlUnit_SetScale(BattleUnit* unit, f32 x, f32 y, f32 z) {
    unit->scale.x = x, unit->scale.y = y, unit->scale.z = z;
}
void BtlUnit_SetDispOffset(BattleUnit* unit, f32 x, f32 y, f32 z) {
    unit->displayOffset.x = x, unit->displayOffset.y = y, unit->displayOffset.z = z;
}
BattleUnitPart* BattleGetUnitPartsPtr(s32 unit, s32 part) {
    BattleUnit* const one = BattleGetUnitPtr(_battleWorkPointer, unit);
    return one != NULL ? BtlUnit_GetPartsPtr(one, part) : NULL;
}
BattleWeapon* BattleGetSelectWeapon(BattleWork* work) {
    (void)work;
    return NULL;
}
/* (Mario's crouch under Bow: his poses have other names here, and he can't be seen) */
void BtlUnit_SetAnim(BattleUnitPart* part, const char* name) {
    (void)part, (void)name;
}
void BtlUnit_SetAnimType(BattleUnitPart* part, s32 type) {
    (void)part, (void)type;
}

s32 irand(s32 max) {
    static u32 sSeed = 1;
    sSeed = sSeed * 1103515245u + 12345u;
    return max > 0 ? (s32)((sSeed >> 16) % (u32)max) : 0;
}
s32 BattleSetStatusDamageFromWeapon(BattleUnit* attacker, BattleUnit* target, BattleUnitPart* part, BattleWeapon* weapon, u32 flags) {
    (void)flags;
    pm64HostSetStatuses(attacker->unitId, target->unitId, part->kindPartParams->partNum, weapon);
    return 0;
}

/* ---- the Stylish press */

s32 BattleAcrobatStart(BattleWork* work, s32 unit, s32 start, s32 end, s32 frames, s32 early) {
    (void)work;
    pm64HostStylishStart(unit, start, end, frames, early);
    return 0;
}
s32 BattleAcrobatMain(BattleWork* work) {
    (void)work;
    return pm64HostIsStylishDecided() ? EVT_RETURN_DONE : EVT_RETURN_BLOCK;
}

static void lakiSpinyLaunch(float sx, float sy, float sz, float tx, float ty, float tz, int frames, float height);
static int pm64Log(void);

/* the row that a move has a unit in, and the one drawn over it */
static struct {
    const BattleUnit* unit;
    signed char anim, overlay;
    float ox, oy, oz;
    int owner;
} sForced[4];

/* This game's own command for a mash meter fills and empties by its own numbers: these are given to it. */
#define PM64_OWN_COMMANDS
static USER_FUNC(pm64AcTime) {
    const int i = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    (void)i; /* (the time is as the script gave it: no faster commands here) */
    return EVT_RETURN_DONE;
}
static USER_FUNC(pm64AcMeter) {
    static const int PERCENT[7] = {130, 120, 110, 100, 90, 80, 70};
    const int frames = evtGetValue(event, event->args[0]), tick = evtGetValue(event, event->args[1]);
    int level = pm64HostGetDifficulty();
    (void)isFirstCall;
    level = level < 0 ? 0 : level > 6 ? 6 : level;
    pm64HostSetMeter(frames * 2, (float)tick * (float)PERCENT[level] / 10000.0f);
    return EVT_RETURN_DONE;
}

#include "../../extern/paper_cut/src/common/pm64_moves/begin.inc"
#include "../../extern/paper_cut/src/common/pm64_moves/scripts.inc"
#include "../../extern/paper_cut/src/common/pm64_moves/weapons.inc"

/* ---------------------------------------------------------------- what is in flight */

static struct {
    int isOn;
    float from[3], to[3], height;
    double start;
    int frames;
} sThrown[PM64_THROWN];

static void lakiSpinyLaunch(float sx, float sy, float sz, float tx, float ty, float tz, int frames, float height) {
    int i;
    for (i = 0; i < PM64_THROWN; i++) {
        if (!sThrown[i].isOn) {
            sThrown[i].isOn = 1;
            sThrown[i].from[0] = sx, sThrown[i].from[1] = sy, sThrown[i].from[2] = sz;
            sThrown[i].to[0] = tx, sThrown[i].to[1] = ty, sThrown[i].to[2] = tz;
            sThrown[i].height = height;
            sThrown[i].start = gcHostTime();
            sThrown[i].frames = frames > 0 ? frames : 1;
            return;
        }
    }
}
int pm64MoveThrown(float (*places)[3], int* row) {
    int i, k, count = 0;
    *row = 21; /* (the spiny spinning) */
    for (i = 0; i < PM64_THROWN; i++) {
        const float t = (float)((gcHostTime() - sThrown[i].start) / sThrown[i].frames);
        if (!sThrown[i].isOn) {
            continue;
        }
        if (t >= 1.0f || !gcHostIsInBattle()) {
            sThrown[i].isOn = 0;
            continue;
        }
        for (k = 0; k < 3; k++) {
            places[count][k] = sThrown[i].from[k] + (sThrown[i].to[k] - sThrown[i].from[k]) * t;
        }
        places[count++][1] += 4.0f * sThrown[i].height * t * (1.0f - t);
    }
    return count;
}

/* ---------------------------------------------------------------- what this game asks */

const void* pm64MoveWeapon(int partner, int index, const char** tag) {
    int i, count = 0;
    unsigned seen = 0;
    if (!readHosts()) {
        return NULL;
    }
    initOwnWeapons();
    /* (in the order of his moves in his own game: Watt's first is there four times, for each hand of the partner whose place she takes) */
    for (count = 0; count < 4; count++) {
        for (i = 0; i < MOVES; i++) {
            if (sMoves[i].p == partner && sMoves[i].move == count && !(seen & (1u << count))) {
                seen |= 1u << count;
                if (count == index) {
                    *tag = sMoves[i].nameKey;
                    return &sMoves[i].ownWeapon;
                }
            }
        }
    }
    return NULL;
}

void pm64MovesStep(void) {
    static double sTime;
    gcUnitsRead();
    gp->inBattle = _battleWorkPointer != NULL;
    if (_battleWorkPointer != NULL) {
        _battleWorkPointer->turnCount = pm64HostGetTurn();
    }
    for (; sTime + 1.0 <= gcHostTime(); sTime += 1.0) {
        pm64MovesFrame();
        if (sBackdrop.time > 0) {
            sBackdrop.time--;
            sBackdrop.cur = sBackdrop.to + (sBackdrop.from - sBackdrop.to) * (float)sBackdrop.time / (float)sBackdrop.max;
        }
        if (_battleWorkPointer == NULL) {
            sBackdrop.cur = sBackdrop.to = 0.0f;
            sBackdrop.time = 0;
        }
    }
    stepEffects();
    gcUnitsWriteBack();
}
void pm64MoveCut(int unit) {
    BattleUnit* const one = BattleGetUnitPtr(_battleWorkPointer, unit);
    int i = forcedSlot(one, 0);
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
int pm64MoveRow(int unit, int* over, float offset[3]) {
    const int i = forcedSlot(BattleGetUnitPtr(_battleWorkPointer, unit), 0);
    if (i < 0 || sForced[i].anim < 0) {
        return -1;
    }
    *over = sForced[i].overlay;
    offset[0] = sForced[i].ox, offset[1] = sForced[i].oy, offset[2] = sForced[i].oz;
    return sForced[i].anim;
}
float pm64MoveDark(void) {
    return sBackdrop.cur;
}
