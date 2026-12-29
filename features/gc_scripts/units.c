/* The units of a battle as Paper Cut's code sees them: the GameCube game's own structures, filled from this game's before a function of a
 * script runs; what the function changed there is given back after it. */
#include "gc.h"

#include "battle/battle.h"
#include "battle/battle_sub.h"
#include "battle/battle_unit.h"
#include "manager/evtmgr.h"
#include "mario/mariost.h"

#include <string.h>

static BattleWork sWork;
static GlobalWork sGlobal;
static BattleUnit sUnits[BATTLE_UNIT_MAX];
static BattleUnitPart sParts[BATTLE_UNIT_MAX][8];
static BattleUnitDefense sDefence[BATTLE_UNIT_MAX][8];
static BattleUnitKind sKinds[BATTLE_UNIT_MAX];
static BattleUnitKindPart sKindParts[BATTLE_UNIT_MAX][8];
static GcUnit sBefore[BATTLE_UNIT_MAX];
static int sTargetNow; /* as the game had it */

BattleWork* _battleWorkPointer; /* NULL outside of battles */
GlobalWork* gp = &sGlobal;

static BattleUnitType getPartnerKind(int party) {
    static const BattleUnitType KINDS[8] = {UNIT_NULL, UNIT_GOOMBELLA, UNIT_KOOPS, UNIT_BOBBERY, UNIT_YOSHI, UNIT_FLURRIE, UNIT_VIVIAN, UNIT_MS_MOWZ};
    return party > 0 && party < 8 ? KINDS[party] : UNIT_NULL;
}

static s8 turnsOf(int index, StatusEffectType type) {
    int turns, strength;
    gcHostGetStatus(index, type, &turns, &strength);
    return (s8)turns;
}

static void fill(int index, const GcUnit* g) {
    BattleUnit* const u = &sUnits[index];
    int i;
    memset(u, 0, sizeof(*u));
    u->unitId = index;
    u->currentKind = u->initialKind = g->kind == GC_UNIT_MARIO     ? UNIT_MARIO
                                      : g->kind == GC_UNIT_PARTNER ? getPartnerKind(g->party)
                                                                   : (BattleUnitType)gcHostGetFoeKind(index);
    u->alliance = (s8)g->side;
    u->level = (u8)g->level;
    u->swallowRate = (s8)g->swallowRate;
    memcpy(&u->position, g->position, sizeof(u->position));
    memcpy(&u->homePosition, g->home, sizeof(u->homePosition));
    memcpy(&u->displayOffset, g->displayOffset, sizeof(u->displayOffset));
    memcpy(&u->rotation, g->rotation, sizeof(u->rotation));
    memcpy(&u->rotationOffset, g->rotationOffset, sizeof(u->rotationOffset));
    memcpy(&u->baseRotation, g->baseRotation, sizeof(u->baseRotation));
    memcpy(&u->scale, g->scale, sizeof(u->scale));
    memcpy(&u->baseScale, g->baseScale, sizeof(u->baseScale));
    u->width = (s16)g->width;
    u->height = (s16)g->height;
    u->sizeMultiplier = 1.0f;
    u->attributeFlags = (BattleUnitAttribute_Flags)g->attributes;
    u->statusFlags = (s32)g->statusFlags;
    u->tokenFlags = (BattleUnitToken_Flags)g->tokens;
    u->maxHp = u->baseMaxHp = (s16)g->maxHp;
    u->currentHp = (s16)g->hp;
    u->maxFp = (s16)g->maxFp;
    u->currentFp = (s16)g->fp;
    u->damagePattern = g->damagePattern;
    u->damageCode = g->damageCode;
    for (i = 0; i < 16; i++) {
        u->work[i] = g->work[i]; /* (to read: scripts set them by btlevtcmd_SetUnitWork) */
    }
    u->movesRemaining = g->moves;
    memcpy(&u->bintaHitOffset, g->faceHit, sizeof(u->bintaHitOffset));
    u->sleepTurns = turnsOf(index, STATUS_SLEEP);
    u->stopTurns = turnsOf(index, STATUS_STOP);
    u->freezeTurns = turnsOf(index, STATUS_FREEZE);
    u->invisibleTurns = turnsOf(index, STATUS_INVISIBLE);
    u->damageEventId = g->isDamageRunning; /* (its number is no script's here: BtlUnit_StopDamage below) */
    {
        int turns, strength;
        gcHostGetStatus(index, STATUS_DEFENSE_UP, &turns, &strength);
        u->defChangeTurns = (s8)turns, u->defChangeStrength = (s8)strength;
    }
    u->hpDamageTaken = (s8)g->hpDamageTaken;
    u->totalHpDamageTaken = g->totalHpDamage;
    u->faceDirection = (s8)g->faceDirection;
    u->kindParams = &sKinds[index];
    sKinds[index].unitType = u->currentKind;
    sKinds[index].maxHp = (s16)g->maxHp;
    sKinds[index].attributeFlags = u->attributeFlags;
    sKinds[index].numParts = (s8)g->partCount;
    sKinds[index].parts = sKindParts[index];
    for (i = 0; i < g->partCount; i++) {
        BattleUnitPart* const p = &sParts[index][i];
        BattleUnitKindPart* const k = &sKindParts[index][i];
        memset(p, 0, sizeof(*p));
        sDefence[index][i].defenses[0] = (s8)g->partDefence[i];
        p->defense = &sDefence[index][i];
        k->partNum = g->partIds[i];
        k->attributes = p->attributes = (PartsAttribute_Flags)g->partAttributes[i];
        k->counterAttributes = p->counterAttributes = (PartsCounterAttribute_Flags)g->partCounterAttributes[i];
        p->kindPartParams = k;
        p->owner = u;
        p->nextPart = i + 1 < g->partCount ? &sParts[index][i + 1] : NULL;
    }
    u->parts = g->partCount > 0 ? sParts[index] : NULL;
}

/* The scripts look at the command for its show alone (how full, how many so far, is it still going): what they set goes through
 * the commands of the game. */
static s32 commandRuns(BattleWork* work) {
    (void)work;
    return 0;
}
static void readCommand(void) {
    BattleActions* const to = &sWork.actionCommands;
    GcCommand from;
    int i;
    gcHostGetCommand(&from);
    to->maincb = from.isRunning ? commandRuns : NULL;
    to->acState = from.isRunning ? 1000 : 1002; /* (1002: over) */
    to->result = from.isRunning ? 1 : from.result;
    for (i = 0; i < 8; i++) {
        to->outputParams[i] = from.outputs[i];
    }
    to->disp.gaugeRatio = from.fill;
    *(s32*)to->work = from.lights;
}

void gcUnitsRead(void) {
    int i;
    _battleWorkPointer = gcHostIsInBattle() ? &sWork : NULL;
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        sWork.units[i] = NULL;
        if (_battleWorkPointer != NULL && gcHostGetUnit(i, &sBefore[i])) {
            fill(i, &sBefore[i]);
            sWork.units[i] = &sUnits[i];
        }
    }
    if (_battleWorkPointer != NULL) {
        int targets[32][2];
        readCommand();
        BattleWorkWeaponTargets* const work = &sWork.weaponTargets;
        work->numTargets = gcHostGetTargets(targets, 32);
        work->currentTarget = (s8)(sTargetNow = gcHostGetTargetNow());
        for (i = 0; i < work->numTargets; i++) {
            work->targets[i].unitIdx = (s16)targets[i][0];
            work->targets[i].partIdx = (s16)targets[i][1];
            work->targetIndices[i] = (s8)i;
        }
    }
}

void gcUnitsWriteBack(void) {
    int i, k;
    if (_battleWorkPointer != NULL && sWork.weaponTargets.currentTarget != (s8)sTargetNow) {
        gcHostSetTargetNow(sTargetNow = sWork.weaponTargets.currentTarget);
    }
    for (i = 0; _battleWorkPointer != NULL && i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* const u = sWork.units[i];
        GcUnit after;
        if (u == NULL) {
            continue;
        }
        after = sBefore[i];
        memcpy(after.position, &u->position, sizeof(after.position));
        memcpy(after.home, &u->homePosition, sizeof(after.home));
        memcpy(after.displayOffset, &u->displayOffset, sizeof(after.displayOffset));
        memcpy(after.rotation, &u->rotation, sizeof(after.rotation));
        memcpy(after.rotationOffset, &u->rotationOffset, sizeof(after.rotationOffset));
        memcpy(after.scale, &u->scale, sizeof(after.scale));
        memcpy(after.baseScale, &u->baseScale, sizeof(after.baseScale));
        after.attributes = (unsigned)u->attributeFlags;
        after.statusFlags = (unsigned)u->statusFlags;
        after.tokens = (unsigned)u->tokenFlags;
        after.moves = u->movesRemaining;
        after.faceDirection = u->faceDirection;
        after.hp = u->currentHp;
        after.fp = u->currentFp;
        after.damagePattern = u->damagePattern;
        after.damageCode = u->damageCode;
        if (sBefore[i].isDamageRunning && u->damageEventId == 0) {
            gcHostStopDamageEvent(i);
        }
        for (k = 0; k < after.partCount; k++) {
            after.partCounterAttributes[k] = (unsigned)sParts[i][k].counterAttributes;
        }
        if (memcmp(&after, &sBefore[i], sizeof(after)) != 0) {
            gcHostSetUnit(i, &sBefore[i], &after);
            sBefore[i] = after;
        }
    }
}

/* ---------------------------------------------------------------- the game's functions for units */

BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 index) {
    return wp != NULL && index >= 0 && index < BATTLE_UNIT_MAX ? wp->units[index] : NULL;
}
BattleUnit* BattleGetMarioPtr(BattleWork* wp) {
    int i;
    for (i = 0; wp != NULL && i < BATTLE_UNIT_MAX; i++) {
        if (wp->units[i] != NULL && sBefore[i].kind == GC_UNIT_MARIO && wp->units[i]->alliance == 0) {
            return wp->units[i];
        }
    }
    return NULL;
}
BattleUnit* BattleGetPartyPtr(BattleWork* wp) {
    int i;
    for (i = 0; wp != NULL && i < BATTLE_UNIT_MAX; i++) {
        if (wp->units[i] != NULL && sBefore[i].kind == GC_UNIT_PARTNER && wp->units[i]->alliance == 0) {
            return wp->units[i];
        }
    }
    return NULL;
}
s32 BattleTransPartyId(BattleUnitType kind) {
    int party;
    for (party = 1; party < 8; party++) {
        if (getPartnerKind(party) == kind) {
            return party;
        }
    }
    return 0;
}
s32 BattleTransID(EventEntry* event, s32 id) {
    const BattleUnit* u = NULL;
    switch (id) {
        case BTL_UNIT_SELF: return event->unitId;
        case BTL_UNIT_MARIO: u = BattleGetMarioPtr(_battleWorkPointer); break;
        case BTL_UNIT_PARTNER: u = BattleGetPartyPtr(_battleWorkPointer); break;
        default: return id;
    }
    return u != NULL ? u->unitId : BTL_UNIT_NONE;
}

BattleUnitPart* BtlUnit_GetPartsPtr(BattleUnit* unit, s32 id) {
    BattleUnitPart* part = unit->parts;
    while (part != NULL && id >= 0 && part->kindPartParams->partNum != id) {
        part = part->nextPart;
    }
    return part;
}
s32 BtlUnit_GetBodyPartsId(BattleUnit* unit) {
    const BattleUnitPart* part;
    for (part = unit->parts; part != NULL; part = part->nextPart) {
        if (part->attributes & PART_ATTR_MAIN) {
            return part->kindPartParams->partNum;
        }
    }
    return -1;
}
void BtlUnit_GetPos(BattleUnit* unit, f32* x, f32* y, f32* z) {
    *x = unit->position.x, *y = unit->position.y, *z = unit->position.z;
}
void BtlUnit_SetPos(BattleUnit* unit, f32 x, f32 y, f32 z) {
    unit->position.x = x, unit->position.y = y, unit->position.z = z;
}
void BtlUnit_GetHomePos(BattleUnit* unit, f32* x, f32* y, f32* z) {
    *x = unit->homePosition.x, *y = unit->homePosition.y, *z = unit->homePosition.z;
}
void BtlUnit_SetRotate(BattleUnit* unit, f32 x, f32 y, f32 z) {
    unit->rotation.x = x, unit->rotation.y = y, unit->rotation.z = z;
}
void BtlUnit_GetStatus(BattleUnit* unit, StatusEffectType type, s8* turns, s8* strength) {
    int t = 0, s = 0;
    gcHostGetStatus(unit->unitId, type, &t, &s);
    if (turns != NULL) {
        *turns = (s8)t;
    }
    if (strength != NULL) {
        *strength = (s8)s;
    }
}
/* (asked for one piece of data only: the event for being blown away) */
BOOL BtlUnit_CheckData(BattleUnit* unit, s32 tag) { return tag == 58 && gcHostHasBlowEvent(unit->unitId); }

BOOL BtlUnit_CheckStatus(BattleUnit* unit, StatusEffectType type) {
    int turns, strength;
    gcHostGetStatus(unit->unitId, type, &turns, &strength);
    return turns != 0;
}
BOOL BtlUnit_SetStatus(BattleUnit* unit, StatusEffectType type, s8 turns, s8 strength) {
    gcHostSetStatus(unit->unitId, type, turns, strength);
    return TRUE;
}

void BattleDamageDirect(s32 attacker, BattleUnit* target, BattleUnitPart* part, s32 damage, s32 fpDamage, u32 result, u32 pattern, s32 flag) {
    (void)pattern, (void)flag;
    gcHostDamageDirect(attacker, target->unitId, part->kindPartParams->partNum, damage, fpDamage, result);
}

/* ---------------------------------------------------------------- the weapons */

/* Only their addresses count: this game has the same ones, by name (scripts.cpp). */
s32 weaponGetPowerDefault(BattleUnit* attacker, BattleWeapon* weapon, BattleUnit* target, BattleUnitPart* part) {
    (void)attacker, (void)target, (void)part;
    return (s32)weapon->hpDamageWork[0];
}
s32 weaponGetPowerFromPartyAttackLv(BattleUnit* attacker, BattleWeapon* weapon, BattleUnit* target, BattleUnitPart* part) {
    (void)attacker, (void)target, (void)part;
    return (s32)weapon->hpDamageWork[1];
}

void gcGetWeapon(const void* weapon, GcWeapon* out) {
    const BattleWeapon* const w = weapon;
    int i;
    memset(out, 0, sizeof(*out));
    out->name = w->name, out->description = w->description, out->help = w->acHelpMsg;
    out->icon = w->icon, out->accuracy = w->baseAccuracy, out->fp = w->baseFpCost, out->sp = w->baseSpCost;
    out->superguards = w->superguardsAllowed, out->bingo = w->bingoSlotChance, out->stylish = w->stylishCommandMultiplier;
    out->element = w->element, out->pattern = w->damagePattern, out->level = w->acLevel;
    out->hasPower = w->hpDamageFn != NULL, out->hasFpPower = w->fpDamageFn != NULL;
    out->isPartyPower = w->hpDamageFn == weaponGetPowerFromPartyAttackLv;
    for (i = 0; i < 8; i++) {
        out->power[i] = (int)w->hpDamageWork[i];
        out->fpPower[i] = (int)w->fpDamageWork[i];
    }
    out->targets = w->targetClassFlags, out->reach = w->targetPropertyFlags, out->special = (unsigned)w->special;
    out->resists = w->counterResistFlags, out->choice = w->targetWeightFlags;
    for (i = 0; i < 12; i++) {
        out->stage[i] = w->stageEffectRates[i];
    }
#define TWO(field, chance, time) out->field[0] = w->chance, out->field[1] = w->time
#define THREE(field, chance, time, strength) out->field[0] = w->chance, out->field[1] = w->time, out->field[2] = w->strength
    TWO(sleep, sleepChance, sleepTime);
    TWO(stop, stopChance, stopTime);
    TWO(dizzy, dizzyChance, dizzyTime);
    THREE(poison, poisonChance, poisonTime, poisonStrength);
    TWO(confuse, confuseChance, confuseTime);
    TWO(electric, electricChance, electricTime);
    TWO(dodgy, dodgyChance, dodgyTime);
    TWO(burn, burnChance, burnTime);
    TWO(freeze, freezeChance, freezeTime);
    THREE(size, sizeChangeChance, sizeChangeTime, sizeChangeStrength);
    THREE(attack, atkChangeChance, atkChangeTime, atkChangeStrength);
    THREE(defense, defChangeChance, defChangeTime, defChangeStrength);
    TWO(allergic, allergicChance, allergicTime);
    out->ohko = w->ohkoChance, out->charge = w->chargeStrength;
    TWO(fast, fastChance, fastTime);
    TWO(slow, slowChance, slowTime);
    out->fright = w->frightChance, out->gale = w->galeForceChance, out->payback = w->paybackTime, out->holdFast = w->holdFastTime;
    TWO(invisible, invisibleChance, invisibleTime);
    TWO(hpRegen, hpRegenTime, hpRegenStrength);
    TWO(fpRegen, fpRegenTime, fpRegenStrength);
#undef TWO
#undef THREE
    out->script = w->attackEvtScript;
}

/* The other way: a weapon of this game's as the scripts know it. */
void gcSetWeapon(const GcWeapon* from, BattleWeapon* w);
void gcSetWeapon(const GcWeapon* from, BattleWeapon* w) {
    int i;
    memset(w, 0, sizeof(*w));
    w->name = from->name, w->description = from->description, w->acHelpMsg = from->help;
    w->icon = (u16)from->icon, w->baseAccuracy = (u8)from->accuracy, w->baseFpCost = (s8)from->fp, w->baseSpCost = (s8)from->sp;
    w->superguardsAllowed = from->superguards, w->bingoSlotChance = from->bingo, w->stylishCommandMultiplier = from->stylish;
    w->element = from->element, w->damagePattern = from->pattern, w->acLevel = from->level;
    w->hpDamageFn = !from->hasPower ? NULL : from->isPartyPower ? weaponGetPowerFromPartyAttackLv : weaponGetPowerDefault;
    for (i = 0; i < 8; i++) {
        w->hpDamageWork[i] = (u32)from->power[i];
        w->fpDamageWork[i] = (u32)from->fpPower[i];
    }
    w->targetClassFlags = from->targets, w->targetPropertyFlags = from->reach, w->special = from->special;
    w->counterResistFlags = from->resists, w->targetWeightFlags = from->choice;
    for (i = 0; i < 12; i++) {
        w->stageEffectRates[i] = (s8)from->stage[i];
    }
    w->dizzyChance = (u8)from->dizzy[0], w->dizzyTime = (u8)from->dizzy[1];
    w->galeForceChance = (u8)from->gale;
    w->attackEvtScript = NULL;
}
