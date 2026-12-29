// The HP at which a boss turns, when the difficulty, level sync or a mode gave it other HP than the game does.
//
// Most of this game's bosses ask for a share of their HP, and those come right by themselves. Some compare with a number:
// Lord Crump's crew comes at 15, Magnus gives up a fist at 20, Doopliss puts himself back at 10. In the scripts of those
// units the unit's own HP are given and taken in the scale of the HP its data has, so the same share is left of the bar.
#include "encore/boss_phases.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "as/context.h"
#include "as/script.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/event.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace {

using wld::btl::unit::BTLUNIT;

const char HOOKTAILS_HEAL[] = "subsetevt_recover_hp_gonbaba_event";

struct Script {
    const char* name;      // the unit's script file
    const char* function;  // the only function that counts so, or null for the whole file
};
const Script SCRIPTS[] = {
    {"btl_unit_boss_kanbu3", nullptr},
    {"btl_unit_boss_magnumBattender", nullptr},
    {"btl_unit_boss_magnumBattenderMkii", nullptr},
    {"btl_unit_boss_rampell", nullptr},
    {"btl_unit_boss_queen_black_peach", nullptr},
    {"btl_unit_enemy_bros_hammer", nullptr},
    {"btl_unit_enemy_bros_boomerang", nullptr},
    {"btl_unit_enemy_bros_fire", nullptr},
    {"btl_unit_enemy_chorobon_gold", nullptr},
    {"btl_unit_enemy_pansy", nullptr},
    {"btl_unit_enemy_pansy_twinkling", nullptr},
    // These ask for shares as well, or take single HP off themselves.
    {"btl_unit_enemy_koburon", "attack_event"},
    {"btl_unit_enemy_prince_mash", "prince_mash_phase_event"},
};

const char* GetFunctionName() {
    const as::Context* context = as::Context::current();
    asIScriptContext* const script = context != nullptr ? context->m_ScriptContext : nullptr;
    const asIScriptFunction* const function = script != nullptr ? script->GetFunction(0) : nullptr;
    return function != nullptr && function->GetName() != nullptr ? function->GetName() : "";
}

/** Whether the unit's HP aren't those of its data. */
bool IsScaled(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_UnitData != nullptr &&
           unit->m_UnitData->m_MaxHp > 0 && unit->m_MaxHp > 0 && unit->m_MaxHp != unit->m_UnitData->m_MaxHp;
}

bool CountsAsItsData(const BTLUNIT* unit, s32 id) {
    if (id != wld::btl::unit::BTLID_SELF || !IsScaled(unit)) {
        return false;
    }
    const char* const name = unit->m_UnitData->m_ScriptFile != nullptr ? unit->m_UnitData->m_ScriptFile : "";
    return std::any_of(std::begin(SCRIPTS), std::end(SCRIPTS), [name](const Script& script) {
        return strcmp(name, script.name) == 0 && (script.function == nullptr || strcmp(GetFunctionName(), script.function) == 0);
    });
}

/** From the scale of the data to the unit's own: to the nearest, but not to nothing and not above its HP. */
s32 Scale(const BTLUNIT* unit, s32 hp) {
    const s32 kind = unit->m_UnitData->m_MaxHp, most = unit->m_MaxHp;
    return hp <= 0 ? hp : std::min(std::max((hp * most + kind / 2) / kind, 1), most);
}

}  // namespace

s32 pce_ToScriptHp(const BTLUNIT* unit, s32 id, s32 hp) {
    if (hp <= 0 || !CountsAsItsData(unit, id)) {
        return hp;
    }
    // Rounded up: "15 or less" holds from 15 parts of its data's HP down, and what lives isn't at 0.
    const s32 kind = unit->m_UnitData->m_MaxHp, most = unit->m_MaxHp;
    return (hp * kind + most - 1) / most;
}

s32 pce_FromScriptHp(const BTLUNIT* unit, s32 id, s32 hp) { return CountsAsItsData(unit, id) ? Scale(unit, hp) : hp; }

s32 pce_GetHordeLoss(const BTLUNIT* unit, s32 count) {
    // The horde flees when half its Fuzzies are gone. With other HP each point takes another number of them, what the division
    // leaves over going to the next point, so that this is still at half its HP.
    static s32 s_Most = 0, s_Rest = 0;
    if (!IsScaled(unit)) {
        s_Most = s_Rest = 0;
        return count;
    }
    if (s_Most != unit->m_MaxHp) {
        s_Most = unit->m_MaxHp;
        s_Rest = 0;
    }
    const s32 number = count * unit->m_UnitData->m_MaxHp + s_Rest;
    s_Rest = number % s_Most;
    fprintf(stderr, "[horde] %d Fuzzies run off, HP %d/%d\n", number / s_Most, unit->m_Hp, s_Most);
    return number / s_Most;
}

s32 pce_FromScriptHeal(const BTLUNIT* unit, s32 id, s32 hp) {
    return id == wld::btl::unit::BTLID_SELF && IsScaled(unit) && strcmp(GetFunctionName(), HOOKTAILS_HEAL) == 0 ? Scale(unit, hp) : hp;
}
