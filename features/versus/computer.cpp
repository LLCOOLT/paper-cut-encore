#include "computer.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "encore/versus.h"
#include "hid/base_pad.h"
#include "hid/manager.h"
#include "port/versus.h"
#include "pouch/pouch.h"
#include "sides.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/weapon/power.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace versus {
namespace {

using namespace wld::btl;
using data::WEAPON;
using unit::BTLUNIT;
using unit::UNITPARTS;

// By skill, in 100: right action commands, guards, superguards among them, moves drawn from all that make sense, turns in which the
// Special Moves are looked at, and in which the charge is.
const s32 COMMAND_CHANCE[] = {45, 75, 95}, GUARD_CHANCE[] = {20, 55, 80}, SUPERGUARD_CHANCE[] = {0, 6, 20};
const s32 CARELESS_CHANCE[] = {35, 12, 0}, SPECIAL_CHANCE[] = {40, 85, 100}, CHARGE_CHANCE[] = {30, 70, 100};
const s32 HEAL_BELOW[] = {25, 40, 45};           // percent of the HP
const f32 THINK_FRAMES[] = {55.0f, 40.0f, 28.0f};  // the menu is up for a moment, as a player's would be
const s32 SHOWSTOPPER_PERCENT[] = {58, 70, 89};
const f32 STUCK_FRAMES = 300.0f;
const s32 FP_WORTH[] = {6, 6, 4}, SP_WORTH[] = {18, 18, 12};
const s32 HP_WORTH = 10, WIN_WORTH = 400, KNOCKOUT_WORTH = 60, ITEM_WORTH = 15;
const s32 IMMUNE_DEFENCE = 99;

int s_Skill = PORT_VERSUS_NORMAL;
f32 s_ThinkFrames = 0.0f;
s32 s_ThinkingUnit = -1;
bool s_IsGood = true, s_IsSpecial = false;

/** One thing the unit can do now. */
struct Option {
    s32 kind = 0, index = 0;  // seq::ACTCLASS_*, and the place in its list
    s32 target = 0;           // in the order of the targets
    s32 score = 0;
    s32 operation = -1;
    std::string partner;
    std::string name;
};

bool Chance(s32 percent) { return adventure::Random(100) < percent; }

bool Has(BTLUNIT* unit, s32 status) {
    s32 turn = 0, power = 0;
    unit->getStatus(status, &turn, &power);
    return turn != 0;
}

s32 GetPower(BTLUNIT* unit, s32 status) {
    s32 turn = 0, power = 0;
    unit->getStatus(status, &turn, &power);
    return turn != 0 ? power : 0;
}

s32 GetMissing(const BTLUNIT* unit, s32 most) { return unit == nullptr || unit->m_Hp <= 0 ? 0 : std::min<s32>(unit->m_MaxHp - unit->m_Hp, most); }

/** What so much damage to `target` is worth. */
s32 GetWorth(const BTLUNIT* target, s32 damage) {
    if (target->m_Hp <= 0 || damage <= 0) {
        return 0;
    }
    s32 worth = std::min<s32>(damage, target->m_Hp) * HP_WORTH;
    const bool falls = damage >= target->m_Hp;
    if (target->m_KindId == UNITKIND_MARIO) {
        return worth * 13 / 10 + (falls ? WIN_WORTH : 0);
    }
    return worth + (falls ? KNOCKOUT_WORTH : 0);
}

s32 GetDefenceIndex(const WEAPON* weapon) {
    switch (weapon->m_Element) {
    case data::WEAPON_ELEMENT_FIRE: return unit::DEFENCE_FIRE;
    case data::WEAPON_ELEMENT_COLD: return unit::DEFENCE_ICE;
    case data::WEAPON_ELEMENT_EXPLOSION: return unit::DEFENCE_EXP;
    case data::WEAPON_ELEMENT_THUNDER: return unit::DEFENCE_THUNDER;
    default: return unit::DEFENCE_NORMAL;
    }
}

/** The damage of one hit with the action command done right. */
s32 GetDamage(BTLUNIT* unit, BTLUNIT* target, UNITPARTS* part, WEAPON* weapon) {
    const weapon::DamageFunction function = data::GetDamageFunction(weapon->m_DamageFunction);
    if (function == nullptr || part == nullptr) {
        return 0;
    }
    s32 power = function(unit, weapon, target, part);
    if (power <= 0) {
        // It depends on the action command, which hasn't been played yet.
        for (const s64 raw : weapon->m_RawPower) {
            power = raw < IMMUNE_DEFENCE ? std::max(power, static_cast<s32>(raw)) : power;
        }
    }
    if (power <= 0) {
        return 0;
    }
    power += (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_BADGE_POWER) != 0 ? unit->m_BadgePowerPlus + unit->m_BadgeMorohaNoYaiba : 0;
    power += (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_CHARGEABLE) != 0 ? GetPower(unit, STATUS_CHARGE) : 0;
    s32 defence = part->m_Defence[GetDefenceIndex(weapon)] + target->m_BadgeBougyoPlus + GetPower(target, STATUS_HARD);
    if (defence >= IMMUNE_DEFENCE) {
        return 0;
    }
    defence = (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE) != 0 ? 0 : defence;
    return std::max(power - defence, 0);
}

/** The chance in 100 that the status takes hold; 0 when it would be no gain. */
s32 GetChance(BTLUNIT* target, s32 status, s32 rate, s32 turns) {
    return rate <= 0 || turns == 0 || Has(target, status) || Has(target, STATUS_ALLERGY) ? 0 : std::min(rate, 100);
}

s32 Count(s32 turns) { return std::clamp(turns, 1, 4); }

s32 GetHarmWorth(const WEAPON& weapon, BTLUNIT* target) {
    if (target->m_Hp <= 0) {
        return 0;
    }
    const s32 turn = target->m_KindId == UNITKIND_MARIO ? 45 : 25;
    const auto add = [&](s32 status, s32 rate, s32 turns, s32 worth) { return worth * Count(turns) * GetChance(target, status, rate, turns) / 100; };
    s32 worth = add(STATUS_SLEEP, weapon.m_SleepRate, weapon.m_SleepTurn, turn);
    worth += add(STATUS_STAN, weapon.m_StopRate, weapon.m_StopTurn, turn);
    worth += add(STATUS_FREEZE, weapon.m_FreezeRate, weapon.m_FreezeTurn, turn);
    worth += add(STATUS_GURUGURU, weapon.m_GuruguruRate, weapon.m_GuruguruTurn, turn / 2);
    worth += add(STATUS_CONFUSION, weapon.m_KonranRate, weapon.m_KonranTurn, turn / 2);
    worth += add(STATUS_SLOW, weapon.m_SlowRate, weapon.m_SlowTurn, turn / 2);
    worth += GetWorth(target, std::max(weapon.m_PoisonStrength, 1) * Count(weapon.m_PoisonTurn)) * 7 / 10 *
             GetChance(target, STATUS_POISON, weapon.m_PoisonRate, weapon.m_PoisonTurn) / 100;
    worth += GetWorth(target, Count(weapon.m_FireTurn)) * 7 / 10 * GetChance(target, STATUS_FIRE, weapon.m_FireRate, weapon.m_FireTurn) / 100;
    if (weapon.m_SizeChangeStrength < 0) {
        worth += add(STATUS_SMALL, weapon.m_SizeChangeRate, weapon.m_SizeChangeTurn, 15);
    }
    if (weapon.m_AttackChangeStrength < 0) {
        worth += add(STATUS_YOWAYOWA, weapon.m_AttackChangeRate, weapon.m_AttackChangeTurn, -12 * weapon.m_AttackChangeStrength);
    }
    if (weapon.m_DefenceChangeStrength < 0) {
        worth += add(STATUS_SOFT, weapon.m_DefenceChangeRate, weapon.m_DefenceChangeTurn, -10 * weapon.m_DefenceChangeStrength);
    }
    return worth;  // (nobody is knocked out or blown away at once in a versus fight: versus.cpp)
}

s32 GetHelpWorth(const WEAPON& weapon, BTLUNIT* target) {
    if (target->m_Hp <= 0) {
        return 0;
    }
    const bool isLead = target->m_KindId == UNITKIND_MARIO;
    const auto add = [&](s32 status, s32 rate, s32 turns, s32 worth) { return worth * GetChance(target, status, rate, turns) / 100; };
    s32 worth = add(STATUS_QUICK, weapon.m_QuickRate, weapon.m_QuickTurn, isLead ? 60 : 40);
    if (weapon.m_AttackChangeStrength > 0) {
        worth += add(STATUS_TUYOTUYO, weapon.m_AttackChangeRate, weapon.m_AttackChangeTurn,
                     14 * weapon.m_AttackChangeStrength * Count(weapon.m_AttackChangeTurn));
    }
    if (weapon.m_SizeChangeStrength > 0) {
        worth += add(STATUS_BIG, weapon.m_SizeChangeRate, weapon.m_SizeChangeTurn, 28 * Count(weapon.m_SizeChangeTurn));
    }
    if (weapon.m_DefenceChangeStrength > 0) {
        worth += add(STATUS_HARD, weapon.m_DefenceChangeRate, weapon.m_DefenceChangeTurn,
                     (isLead ? 12 : 8) * weapon.m_DefenceChangeStrength * Count(weapon.m_DefenceChangeTurn));
    }
    worth += add(STATUS_DODGE, weapon.m_YokeyokeRate, weapon.m_YokeyokeTurn, (isLead ? 25 : 15) * Count(weapon.m_YokeyokeTurn));
    worth += add(STATUS_TRANS, weapon.m_TransRate, weapon.m_TransTurn, isLead ? 40 : 20);
    worth += add(STATUS_BIRIBIRI, weapon.m_BiribiriRate, weapon.m_BiribiriTurn, 12 * Count(weapon.m_BiribiriTurn));
    if (weapon.m_RegenerationHpTurn > 0 && target->m_Hp * 100 < target->m_MaxHp * 70) {
        worth += GetMissing(target, std::max(weapon.m_RegenerationHpStrength, 1) * Count(weapon.m_RegenerationHpTurn)) * (isLead ? 10 : 6);
    }
    worth += weapon.m_CounterTurn != 0 && !Has(target, STATUS_COUNTER) ? (isLead ? 25 : 15) : 0;
    return worth;
}

BTLUNIT* GetTarget(s32 i, UNITPARTS** part) {
    const WeaponTarget& entry = g_WeaponTargetWork.m_Targets[g_WeaponTargetWork.m_Order[i]];
    BTLUNIT* const target = g_BattleWork->getUnit(entry.m_UnitId);
    *part = target != nullptr ? target->getParts(entry.m_PartsId) : nullptr;
    return target;
}

bool IsPlayers(const BTLUNIT* unit) { return unit->m_KindId == UNITKIND_MARIO || unit->m_KindId == UNITKIND_PARTY; }

/** The Special Moves by their weapons, in Paper Cut's order. */
enum Special { SPECIAL_GENKI, SPECIAL_DEKA, SPECIAL_STOP, SPECIAL_MUKI, SPECIAL_SCISSOR, SPECIAL_GENKI_ALL, SPECIAL_SUKI, SPECIAL_ZUBASTAR, SPECIAL_NONE };

/** What a Special Move is worth: a guess at its damage, or what it heals. */
s32 JudgeSpecial(const Option& option, const WEAPON& weapon, BTLUNIT* unit) {
    static const s32 DAMAGE[] = {0, 3, 0, 0, 5, 0, 0, 10};
    BTLUNIT* const partner = g_BattleWork->getParty();
    s32 worth = 0;
    const auto forFoes = [&](auto judge) {
        for (BTLUNIT* target : g_BattleWork->m_Units) {
            if (target != nullptr && IsPlayers(target) && target->m_Belong != unit->m_Belong && target->m_Hp > 0 &&
                (target->m_UnitFlags & unit::UNITFLAG_NoPartyCharactor) == 0) {
                worth += judge(target);
            }
        }
    };
    switch (option.index) {
    case SPECIAL_GENKI:
    case SPECIAL_GENKI_ALL: {
        if (unit->m_Hp * 100 >= unit->m_MaxHp * HEAL_BELOW[s_Skill]) {
            return 0;
        }
        const bool isBig = option.index == SPECIAL_GENKI_ALL;
        worth = GetMissing(unit, isBig ? 20 : 8) * 14 + GetMissing(partner, isBig ? 20 : 6) * 7;
        if (unit->m_Fp * 100 < unit->m_MaxFp * 30) {
            worth += std::min<s32>(unit->m_MaxFp - unit->m_Fp, isBig ? 15 : 6) * 4;
        }
        break;
    }
    case SPECIAL_DEKA:
    case SPECIAL_SCISSOR:
    case SPECIAL_ZUBASTAR: forFoes([&](BTLUNIT* target) { return GetWorth(target, DAMAGE[option.index]); }); break;
    case SPECIAL_STOP: forFoes([](BTLUNIT* target) { return Has(target, STATUS_STAN) ? 0 : target->m_KindId == UNITKIND_MARIO ? 45 : 25; }); break;
    case SPECIAL_MUKI: worth = Has(unit, STATUS_TUYOTUYO) ? 0 : 70; break;
    case SPECIAL_SUKI:
        forFoes([](BTLUNIT* target) {
            return portVersusShowstopperSoft() ? GetWorth(target, (target->m_MaxHp * SHOWSTOPPER_PERCENT[s_Skill] + 299) / 300)
                                               : GetWorth(target, target->m_Hp) / 3 * SHOWSTOPPER_PERCENT[s_Skill] / 100;
        });
        break;
    default: return 0;
    }
    return worth - weapon.m_SpCost * SP_WORTH[s_Skill];
}

/** Which of the eight stars' moves this is. */
s32 GetSpecial(const WEAPON& weapon) {
    static const char* const NAMES[] = {"MARIO_WEAPON_GENKI0",  "MARIO_WEAPON_DEKA",   "MARIO_WEAPON_BAKUGAME", "MARIO_WEAPON_MUKI",
                                        "MARIO_WEAPON_SCISSOR", "MARIO_WEAPON_GENKI1", "MARIO_WEAPON_SUKI",     "MARIO_WEAPON_ZUBASTAR"};
    for (s32 i = 0; i < 8; i++) {
        if (strcmp(weapon.m_Name, NAMES[i]) == 0) {
            return i;
        }
    }
    return SPECIAL_NONE;
}

/** Fills in what `option` is worth, and its best target; the targets have been looked up. */
void Judge(Option* option, const CommandWeapon& entry, BTLUNIT* unit) {
    WEAPON* const weapon = entry.m_Weapon;
    if (weapon->m_SpCost > 0 && option->kind != seq::ACTCLASS_SUPER_ACTION) {
        return;
    }
    if (weapon->m_AttackEvent == nullptr || (weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_TATTLE) != 0) {
        return;  // nothing to learn of a player's side
    }
    const s32 count = g_WeaponTargetWork.m_TargetCount;
    if (count <= 0) {
        return;
    }
    if (option->kind == seq::ACTCLASS_SUPER_ACTION) {
        Option special = *option;
        special.index = GetSpecial(*weapon);
        option->score = JudgeSpecial(special, *weapon, unit);
        return;
    }
    const bool isSingle = (weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0;
    const wld::fld::item::ItemData* const item =
        option->kind == seq::ACTCLASS_ITEM && entry.m_ItemId[0] != '\0' ? wld::fld::data::GetItemData(entry.m_ItemId) : nullptr;
    const bool isHealing = item != nullptr && (item->hpGain > 0 || item->fpGain > 0);
    s32 best = 0, bestAt = -1, sum = 0;
    for (s32 i = 0; i < count; i++) {
        UNITPARTS* part = nullptr;
        BTLUNIT* const target = GetTarget(i, &part);
        if (target == nullptr || !IsPlayers(target)) {
            continue;
        }
        const bool isOwn = target->m_Belong == unit->m_Belong;
        const bool isLead = target->m_KindId == UNITKIND_MARIO;
        s32 worth = 0;
        if (isHealing) {
            // On whoever is lowest, once that is low.
            if (!isOwn || target->m_Hp <= 0) {
                continue;
            }
            if (item->hpGain > 0 && target->m_Hp * 100 < target->m_MaxHp * HEAL_BELOW[s_Skill]) {
                worth = GetMissing(target, item->hpGain) * (isLead ? 14 : 9);
            }
            if (item->fpGain > 0 && isLead && target->m_Fp * 100 < target->m_MaxFp * 30) {
                worth += std::min<s32>(target->m_MaxFp - target->m_Fp, item->fpGain) * 4;
            }
        } else if (isOwn) {
            worth = GetHelpWorth(*weapon, target);
            if (worth <= 0) {
                continue;
            }
        } else {
            // (most jumps land twice)
            worth = GetWorth(target, GetDamage(unit, target, part, weapon) * (option->kind == seq::ACTCLASS_JUMP ? 2 : 1)) +
                    GetHarmWorth(*weapon, target);
        }
        sum += worth;
        if (bestAt < 0 || worth > best) {
            best = worth;
            bestAt = i;
        }
    }
    if (bestAt < 0 || (isHealing && best <= 0)) {
        return;
    }
    option->target = isSingle ? bestAt : 0;
    option->score = isSingle || isHealing ? best : sum;
    if (isHealing) {
        return;
    }
    if (isSingle && s_Skill == PORT_VERSUS_EASY && Chance(40)) {
        option->target = adventure::Random(count);
    }
    if (option->score <= 0) {
        option->score = weapon->m_DamageFunction == nullptr ? 1 : 0;
        return;
    }
    option->score -= unit->getWeaponCost(weapon) * FP_WORTH[s_Skill] + (option->kind == seq::ACTCLASS_ITEM ? ITEM_WORTH : 0);
    option->score = std::max(option->score, 1);
}

CommandCursor* GetCursor(CommandWork* command, s32 kind) {
    switch (kind) {
    case seq::ACTCLASS_JUMP: return &command->m_JumpCursor;
    case seq::ACTCLASS_HAMMER: return &command->m_HammerCursor;
    case seq::ACTCLASS_PARTY_TECH: return &command->m_PartyTechCursor;
    case seq::ACTCLASS_SUPER_ACTION: return &command->m_SuperActionCursor;
    default: return &command->m_ItemCursor;
    }
}

/** Another partner comes in when the one who is out is down. */
bool FindPartner(CommandWork* command, const BTLUNIT* unit, Option* option) {
    const BTLUNIT* const partner = g_BattleWork->getParty();
    if (unit->m_KindId != UNITKIND_MARIO || partner == nullptr || partner->m_Hp > 0) {
        return false;
    }
    const s32 count = command->makePartyTable();
    for (s32 i = 0; i < count; i++) {
        if (command->m_ChangeParty[i].m_Enable) {
            option->kind = seq::ACTCLASS_OPERATION;
            option->operation = seq::ACT_OPERATION_CHANGE;
            option->partner = command->m_ChangeParty[i].m_Kind;
            option->score = 120;
            return true;
        }
    }
    return false;
}

/** The charge, when no hit now would win: 2 a badge on the next move, twice as good for a jump's two hits. */
bool FindCharge(CommandWork* command, BTLUNIT* unit, s32 best, Option* option) {
    const s32 charge = GetPower(unit, STATUS_CHARGE);
    if (unit->m_BadgeCharge == 0 || charge >= 4 || best >= WIN_WORTH || !Chance(CHARGE_CHANCE[s_Skill])) {
        return false;
    }
    command->makeOperationTable();
    const s32 count = unit->m_KindId == UNITKIND_MARIO ? command->m_MarioOperation.m_Num : command->m_PartyOperation.m_Num;
    for (s32 i = 0; i < count; i++) {
        const CommandOperation& entry = command->m_Operations[i];
        if (entry.m_Kind != seq::ACT_OPERATION_CHARGE || !entry.m_Enable) {
            continue;
        }
        const s32 worth = 2 * unit->m_BadgeCharge * (charge > 0 ? 11 : 22) - entry.m_Cost * FP_WORTH[s_Skill];
        if (worth > best) {
            option->kind = seq::ACTCLASS_OPERATION;
            option->operation = entry.m_Kind;
            option->score = worth;
            return true;
        }
    }
    return false;
}

std::vector<Option> ListOptions(CommandWork* command, BTLUNIT* unit) {
    std::vector<Option> options;
    const bool isHero = unit->m_KindId == UNITKIND_MARIO;
    const bool looksAtSpecials = Chance(SPECIAL_CHANCE[s_Skill]);
    const CommandCursor& ring = isHero ? command->m_MarioActClass : command->m_PartyActClass;
    const s32 entries = ring.m_Num;
    for (s32 i = 0; i < entries; i++) {
        const s32 kind = command->m_Ring[i].m_Kind;
        const bool isWeapon = kind == seq::ACTCLASS_JUMP || kind == seq::ACTCLASS_HAMMER || kind == seq::ACTCLASS_PARTY_TECH || kind == seq::ACTCLASS_ITEM ||
                              (kind == seq::ACTCLASS_SUPER_ACTION && looksAtSpecials);
        if (!command->m_Ring[i].m_Enable || !isWeapon) {
            continue;
        }
        CommandCursor* const cursor = GetCursor(command, kind);
        const CommandCursor kept = *cursor;
        const s32 count = command->makeSelectWeaponTable(kind);
        for (s32 k = 0; k < count; k++) {
            const CommandWeapon& entry = command->m_Weapons[k];
            if (!entry.m_Enable || entry.m_Weapon == nullptr) {
                continue;
            }
            Option option;
            option.kind = kind;
            option.index = k;
            option.name = entry.m_Weapon->m_Name;
            command->selectWeaponDecide(kind, k);
            Judge(&option, entry, unit);
            if (option.score > 0) {
                options.push_back(option);
            }
        }
        *cursor = kept;
    }
    return options;
}

/** The option in the menus' place, as if it had been picked there. */
void Enter(CommandWork* command, const Option& option) {
    command->m_ActKind = option.kind;
    command->m_EventEnded = false;
    if (option.kind == seq::ACTCLASS_OPERATION) {
        command->m_OperationKind = option.operation;
        command->m_ChangePartyKind = option.partner;
    } else {
        command->makeSelectWeaponTable(option.kind);
        GetCursor(command, option.kind)->m_Index = option.index;
        command->selectWeaponDecide(option.kind, option.index);
        WeaponTargetWork& targets = g_WeaponTargetWork;
        if ((targets.m_Weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0 && option.target < targets.m_TargetCount) {
            targets.m_Current = option.target;
        }
    }
    command->endCommandInput();
    command->m_State = COMMAND_STATE_DECIDED;
}

}  // namespace

void ResetComputer(int skill) {
    s_Skill = std::clamp<int>(skill, PORT_VERSUS_EASY, PORT_VERSUS_HARD);
    s_ThinkFrames = 0.0f;
    s_ThinkingUnit = -1;
    s_IsGood = true;
}

void Decide(CommandWork* command, s32 operation) {
    Option option;
    option.kind = seq::ACTCLASS_OPERATION;
    option.operation = operation;
    Enter(command, option);
}

bool ChooseCommand(CommandWork* command, BTLUNIT* unit) {
    if (command->m_State == COMMAND_STATE_START || command->m_State == COMMAND_STATE_DECIDED) {
        s_ThinkFrames = 0.0f;
        return false;
    }
    if (s_ThinkingUnit != unit->m_Id) {
        s_ThinkingUnit = unit->m_Id;
        s_ThinkFrames = 0.0f;
    }
    s_ThinkFrames += pouch::g_PouchData->fieldTimeStep;
    // (the lists open by themselves in the second and third use of items: then they are what it chooses from)
    const bool isList = command->m_State == COMMAND_STATE_WEAPON;
    if (command->m_State != COMMAND_STATE_RING && !isList) {
        if (s_ThinkFrames < STUCK_FRAMES) {
            return false;
        }
        fprintf(stderr, "[versus] the computer: the menu is stuck in state %d\n", command->m_State);
        s_ThinkFrames = 0.0f;
        Decide(command, seq::ACT_OPERATION_DEFEND);
        return true;
    }
    if (s_ThinkFrames < THINK_FRAMES[s_Skill]) {
        return false;
    }
    s_ThinkFrames = 0.0f;
    std::vector<Option> options = ListOptions(command, unit);
    Option pick;
    s32 best = 0;
    for (const Option& option : options) {
        if (option.score > best) {
            best = option.score;
            pick = option;
        }
    }
    Option other;
    if (FindPartner(command, unit, &other) && other.score > best) {
        pick = other;
    } else if (FindCharge(command, unit, best, &other)) {
        pick = other;
    } else if (!options.empty() && Chance(CARELESS_CHANCE[s_Skill])) {
        pick = options[adventure::Random(static_cast<s32>(options.size()))];
    }
    if (pick.score <= 0) {
        // Nothing helps: an Appeal while there is room for star power, else he defends himself.
        s32 most = 0;
        pick = Option();
        pick.kind = seq::ACTCLASS_OPERATION;
        pick.operation = GetStarPower(SIDE_LUIGI, &most) < most ? seq::ACT_OPERATION_APPEAL : seq::ACT_OPERATION_DEFEND;
    }
    s_IsSpecial = pick.kind == seq::ACTCLASS_SUPER_ACTION;
    s_IsGood = Chance(COMMAND_CHANCE[s_Skill]);
    fprintf(stderr, "[versus] the computer, unit %d: %s%s (kind %d, operation %d), worth %d of %d choices, its action command %s\n", unit->m_Id,
            pick.name.c_str(), pick.partner.c_str(), pick.kind, pick.operation, pick.score, static_cast<int>(options.size()),
            s_IsGood ? "right" : "wrong");
    Enter(command, pick);
    return true;
}

s32 DrawGuard() {
    const s32 drawn = adventure::Random(100);
    return drawn < SUPERGUARD_CHANCE[s_Skill] ? ac::DFACRESULT_COUNTER : drawn < GUARD_CHANCE[s_Skill] ? ac::DFACRESULT_SUCCESS : 0;
}

// (the Special Moves' games are always played out, as in Paper Cut)
bool IsCommandGood() { return s_IsGood || s_IsSpecial; }

namespace {

/** The pad that the action commands of the computer are played on. */
class ComputerPad : public hid::BasePad {
public:
    void read(u32*, f32 (*)[4]) override {}
    void set(u32 hold, f32 x, f32 y) {
        m_Trigger = hold & ~m_Hold;
        m_Release = m_Hold & ~hold;
        m_Repeat[0] = m_Trigger;
        m_Hold = hold;
        m_Sticks[0] = x;
        m_Sticks[1] = y;
        m_Sticks[2] = m_Sticks[3] = 0.0f;
    }
};
ComputerPad s_Pad;

}  // namespace

const hid::BasePad& GetComputerPad() { return s_Pad; }

}  // namespace versus
}  // namespace pce

bool pce_VersusTakesHands(u32 keys, f32 x, f32 y) {
    using namespace pce::versus;
    if (!HasSides() || !IsComputers(GetActingSide())) {
        s_Pad.set(0, 0.0f, 0.0f);
        return false;
    }
    static const struct {
        u32 key, button;
    } BUTTONS[] = {
        {wld::btl::BTLPAD_A, hid::PAD_A},           {wld::btl::BTLPAD_B, hid::PAD_B},
        {wld::btl::BTLPAD_X, hid::PAD_X},           {wld::btl::BTLPAD_Y, hid::PAD_Y},
        {wld::btl::BTLPAD_TRIGGERLEFT, hid::PAD_L}, {wld::btl::BTLPAD_TRIGGERRIGHT, hid::PAD_R},
        {wld::btl::BTLPAD_PAD_UP, hid::PAD_UP},     {wld::btl::BTLPAD_PAD_DOWN, hid::PAD_DOWN},
        {wld::btl::BTLPAD_PAD_LEFT, hid::PAD_LEFT}, {wld::btl::BTLPAD_PAD_RIGHT, hid::PAD_RIGHT},
    };
    u32 hold = 0;
    for (const auto& entry : BUTTONS) {
        hold |= (keys & entry.key) != 0 ? entry.button : 0;
    }
    hold |= x > 0.5f ? hid::PAD_LS_RIGHT : x < -0.5f ? hid::PAD_LS_LEFT : 0;
    hold |= y > 0.5f ? hid::PAD_LS_UP : y < -0.5f ? hid::PAD_LS_DOWN : 0;
    s_Pad.set(hold, x, y);
    return true;
}
