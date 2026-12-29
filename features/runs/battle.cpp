// The battles of the runs: choosing one of the game's enemy groups by a number, stronger enemies, and the rules that a run
// adds to its battles.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "framework/mode.h"
#include "fs/elf_file.h"
#include "runs/runs.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

using namespace wld::btl;
using unit::BTLUNIT;

namespace {

// The rules, one bit each. The scripts use the same order.
enum Rule : u32 {
    RULE_CHARGED = 1 << 0,
    RULE_NO_ITEMS = 1 << 1,
    RULE_POISON = 1 << 2,
    RULE_DOUBLE_DAMAGE = 1 << 3,
    RULE_HARD = 1 << 4,
    RULE_COUNTER_ONLY = 1 << 5,
    RULE_TIGHT_COMMANDS = 1 << 6,
    RULE_DOUBLE_HP = 1 << 7,
    RULE_NO_GUARD = 1 << 8,
    RULE_FAST = 1 << 9,
};

struct Foes {
    s32 hpPercent = 100;
    s32 attackPercent = 100;
    u32 rules = 0;
} s_Foes;

// Longer than any battle.
const s32 WHOLE_BATTLE = 999;

/** A mode that was left in the middle of a battle can't tidy up, so its rules only count while a mode is on. */
bool Has(u32 rule) { return (s_Foes.rules & rule) != 0 && pce::features::IsModeOn(); }

bool IsFoe(const BTLUNIT* unit) { return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_MONSTER; }

bool IsOurs(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER && (unit->m_KindId == UNITKIND_MARIO || unit->m_KindId == UNITKIND_PARTY);
}

s16 ToHp(s64 hp) { return static_cast<s16>(std::min<s64>(std::max<s64>(hp, 1), 9999)); }

/** The next number of a row that is the same for the same start on every machine (splitmix64). */
u32 NextRandom(u64* state) {
    *state += 0x9e3779b97f4a7c15ull;
    u64 value = *state;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return static_cast<u32>((value ^ (value >> 31)) >> 32);
}

/** Whether the group is a fight as Mario meets it on the way: no boss, no scene of the story, no lesson. */
bool IsOrdinary(const data::BattleGroupData& group) {
    // This one flag is on most of the Pit's groups; any other marks a battle that needs its place in the story.
    const u32 PIT_FLAG = 0x10000000;
    const size_t length = strlen(group.name);
    const char KILLER[] = "_killer";
    const size_t killer = sizeof(KILLER) - 1;
    return (group.flags & ~PIT_FLAG) == 0 && group.unitNum > 0 && strstr(group.name, "lec") == nullptr &&
           !(length > killer && strcmp(group.name + length - killer, KILLER) == 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, in the namespace "runs"
// ---------------------------------------------------------------------------------------------------------------------

as::string ChooseBattle(const as::string& area, const as::string& start, s32 number) {
    as::Context::current()->done();
    return as::string(pce::runs::ChooseBattle(area.c_str(), start.c_str(), number).c_str());
}

/** The number at `place` in the row of `seed`: from 0 to `count` - 1, the same each time. */
s32 Pick(s32 seed, s32 place, s32 count) {
    as::Context::current()->done();
    u64 state = (static_cast<u64>(static_cast<u32>(seed)) << 32) ^ static_cast<u32>(place);
    NextRandom(&state);
    return count > 0 ? static_cast<s32>(NextRandom(&state) % static_cast<u32>(count)) : 0;
}

void SetFoes(s32 hpPercent, s32 attackPercent, u32 rules) {
    pce::runs::SetFoes(hpPercent, attackPercent, rules);
    as::Context::current()->done();
}

as::RegisterNamespace s_Namespace("runs");
as::RegisterGlobalFunction s_ChooseBattle("runs", asFUNCTION(ChooseBattle), "string ChooseBattle(const string& area, const string& start, int number)");
as::RegisterGlobalFunction s_Pick("runs", asFUNCTION(Pick), "int Pick(int seed, int place, int count)");
as::RegisterGlobalFunction s_SetFoes("runs", asFUNCTION(SetFoes), "void SetFoes(int hp_percent, int attack_percent, as_u32 rules)");

}  // namespace

namespace pce {
namespace runs {

/**
 * One of the ordinary battles of `area` whose name begins with `start`; `number` decides which. Nothing when there is none.
 * The battle has to be the next one that is fought: the area's battles stay loaded.
 */
std::string ChooseBattle(const std::string& area, const std::string& start, int number) {
    data::LoadMapDispos(area.c_str());
    if (data::g_DisposRes.get() == nullptr) {
        return "";
    }
    fs::ElfFile* file = data::g_DisposRes.getAs<wld::res::ResElf>()->m_File;
    const data::BattleGroupData* group =
        file != nullptr ? static_cast<const data::BattleGroupData*>(file->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    std::vector<const char*> names;
    for (; group != nullptr && group->name != nullptr; group++) {
        // (the teams of the Glitz Pit have rules of the arena, and are for whoever asks for them)
        const bool isTeam = start == "tou_rank_";
        if ((isTeam || IsOrdinary(*group)) && strncmp(group->name, start.c_str(), start.size()) == 0) {
            names.push_back(group->name);
        }
    }
    if (names.empty()) {
        fprintf(stderr, "[runs] %s has no battle that begins with '%s'\n", area.c_str(), start.c_str());
        return "";
    }
    return names[static_cast<u32>(number) % names.size()];
}

void SetFoes(int hpPercent, int attackPercent, u32 rules) {
    s_Foes.hpPercent = std::max(hpPercent, 1);
    s_Foes.attackPercent = std::max(attackPercent, 1);
    s_Foes.rules = rules;
}

}  // namespace runs
}  // namespace pce

/** Called by pce_RunsFrame while no mode is on. */
void pce_RunsForgetFoes() { s_Foes = Foes(); }

void pce_RunsUnitEntry(BTLUNIT* unit) {
    if (!IsFoe(unit) || !pce::features::IsModeOn()) {
        return;
    }
    const s32 percent = s_Foes.hpPercent * (Has(RULE_DOUBLE_HP) ? 2 : 1);
    if (percent != 100) {
        unit->m_BaseMaxHp = ToHp(static_cast<s64>(unit->m_BaseMaxHp) * percent / 100);
        unit->m_MaxHp = unit->m_BaseMaxHp;
        unit->m_Hp = unit->m_BaseMaxHp;
    }
}

void pce_RunsFirstTurn() {
    if (s_Foes.rules == 0 || !pce::features::IsModeOn()) {
        return;
    }
    if (Has(RULE_NO_ITEMS)) {
        // The game's own lock on the items, as when an enemy takes the command away.
        g_BattleWork->m_MarioItemDisableTurn = WHOLE_BATTLE;
    }
    for (s32 i = 0; i < UNIT_MAX; i++) {
        BTLUNIT* unit = g_BattleWork->m_Units[i];
        if (unit == nullptr || unit->m_Hp < 1) {
            continue;
        }
        if (IsFoe(unit)) {
            if (Has(RULE_CHARGED)) {
                unit->setStatus(STATUS_CHARGE, WHOLE_BATTLE, 2);
            }
            if (Has(RULE_HARD)) {
                unit->setStatus(STATUS_HARD, WHOLE_BATTLE, 1);
            }
            if (Has(RULE_FAST)) {
                unit->setStatus(STATUS_QUICK, 1, 0);
            }
        } else if (IsOurs(unit)) {
            if (Has(RULE_NO_ITEMS) && unit->m_KindId == UNITKIND_PARTY) {
                unit->m_ItemDisableTurn = WHOLE_BATTLE;
            }
            if (Has(RULE_POISON)) {
                unit->setStatus(STATUS_POISON, 3, 1);
            }
            if (Has(RULE_TIGHT_COMMANDS)) {
                // As if two of the badge were worn. A partner who comes in later in the battle does not have it.
                unit->m_BadgeAcDifficult += 2;
            }
        }
    }
}

s32 pce_RunsDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage) {
    if (damage < 1 || !pce::features::IsModeOn() || !IsFoe(attacker) || !IsOurs(target)) {
        return damage;
    }
    const s32 percent = s_Foes.attackPercent * (Has(RULE_DOUBLE_DAMAGE) ? 2 : 1);
    return percent == 100 ? damage : std::max(1, static_cast<s32>(static_cast<s64>(damage) * percent / 100));
}

void pce_RunsGuard(f32* guardTime, f32* counterTime) {
    if (Has(RULE_COUNTER_ONLY) || Has(RULE_NO_GUARD)) {
        *guardTime = 0.0f;
    }
    if (Has(RULE_NO_GUARD)) {
        *counterTime = 0.0f;
    }
}
