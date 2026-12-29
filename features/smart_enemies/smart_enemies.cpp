// Smarter enemies: whom an enemy goes for, and when it uses a healing item. pick_move.cpp has which of its moves it makes.
#include "smart_enemies.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "adventure_core/core.h"
#include "dungeon_master/look_ahead.h"
#include "encore/adventure.h"
#include "encore/smart_enemies.h"
#include "paper_cut/fights_rules.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/fld/data/item_data.h"

using wld::btl::unit::BTLUNIT;
using pce::smart_enemies::IsSmart;

bool pce::smart_enemies::IsSmart(const BTLUNIT* unit) {
    using namespace wld::btl::unit;
    return unit != nullptr && unit->m_Belong == BTL_BELONG_MONSTER && unit->m_KindId == wld::btl::UNITKIND_ENEMY &&
           (unit->m_Token & UNITTOKEN_CONFUSE_ACT) == 0 && pce::fights::GetRule("smart_foes") != 0 && !pce::adventure::IsLesson();
}

namespace {

bool IsHurt(const BTLUNIT& unit) { return unit.m_Hp > 0 && unit.m_Hp * 2 <= unit.m_MaxHp; }

/** What the weapon would take from `target`, roughly: 0 when it does no damage or it can't be told. */
s32 GuessDamage(const BTLUNIT& attacker, const BTLUNIT& target, const wld::btl::data::WEAPON* weapon) {
    if (weapon == nullptr || weapon->m_DamageFunction == nullptr || weapon->m_RawPower[0] <= 0 || weapon->m_RawPower[0] > 99) {
        return 0;
    }
    s32 damage = static_cast<s32>(weapon->m_RawPower[0]) + attacker.m_Status.m_AttackPower - target.m_Status.m_DefencePower;
    if ((weapon->m_SpecialFlags & wld::btl::data::WEAPON_SPECIAL_FLAG_CHARGEABLE) != 0) {
        damage += attacker.m_Status.m_Charge;
    }
    return pce_ChangeDamage(&attacker, &target, std::max(0, damage), false);
}

/** How much the enemy wants to attack `target`. */
f32 Score(const BTLUNIT& attacker, const BTLUNIT& target, const wld::btl::data::WEAPON* weapon) {
    const f32 share = target.m_MaxHp > 0 ? static_cast<f32>(target.m_Hp) / static_cast<f32>(target.m_MaxHp) : 1.0f;
    f32 score = 100.0f + 80.0f * (1.0f - share);
    const s32 damage = GuessDamage(attacker, target, weapon);
    if (damage > 0 && damage >= target.m_Hp) {
        score += target.m_KindId == wld::btl::UNITKIND_MARIO ? 180.0f : 120.0f;
    } else if (target.m_Hp <= 5 || share <= 0.25f) {
        score += 40.0f;
    }
    if (!target.canAct()) {
        score += 40.0f;  // it can't guard either
    }
    if (target.m_Status.m_TransTurn > 0) {
        score *= 0.3f;
    }
    if (target.m_Status.m_DodgeTurn > 0) {
        score *= 0.6f;
    }
    if (target.m_Status.m_CounterTurn > 0) {
        score *= 0.6f;
    }
    if (target.m_Status.m_DefencePower > 0) {
        score *= 0.85f;
    }
    if (target.m_KindId == wld::btl::UNITKIND_MARIO && target.m_Hp <= 5 && target.m_Hp > 0) {
        score += 30.0f;  // press advantage when Mario is in Danger/Peril
    }
    if (target.m_Status.m_SleepTurn > 0 || target.m_Status.m_FreezeTurn > 0) {
        score -= 25.0f;  // prefer not waking a disabled target
    }
    return score;
}

}  // namespace

void pce_ChangeEnemyTarget(const wld::btl::WeaponTargetWork& work, s32* unitId, s32* partsId) {
    using namespace wld::btl;
    const BTLUNIT* attacker = g_BattleWork->getUnit(work.m_AttackUnitId);
    const BTLUNIT* picked = *unitId >= 0 ? g_BattleWork->getUnit(*unitId) : nullptr;
    static const bool s_IsLogged = getenv("PCE_FOES_LOG") != nullptr;
    if (s_IsLogged && !look_ahead::IsLooking() && attacker != nullptr && attacker->m_Belong == unit::BTL_BELONG_MONSTER && work.m_Weapon != nullptr) {
        fprintf(stderr, "[foes] turn %d, unit %d (%d of %d HP) makes %s\n", g_BattleWork->m_Turn, attacker->m_Id, attacker->m_Hp, attacker->m_MaxHp,
                work.m_Weapon->m_Name);
    }
    if (!IsSmart(attacker) || picked == nullptr) {
        return;
    }
    // What is meant for its own side goes to whoever is hurt the most.
    if (picked->m_Belong == attacker->m_Belong) {
        const data::WEAPON* const weapon = work.m_Weapon;
        const char* const item = weapon != nullptr ? weapon->m_ItemId : nullptr;
        const bool isHealingItem = item != nullptr && strcmp(item, "ITEM_NULL") != 0 && wld::fld::data::GetItemData(item)->hpGain > 0;
        const bool isHealingMove = weapon != nullptr && weapon->m_RawPower[0] < 0;
        if (!isHealingItem && !isHealingMove) {
            return;
        }
        for (s32 i = 0; i < work.m_TargetCount; i++) {
            const WeaponTarget& target = work.m_Targets[work.m_Order[i]];
            const BTLUNIT* unit = g_BattleWork->getUnit(target.m_UnitId);
            if (unit != nullptr && unit->m_Belong == attacker->m_Belong && unit->m_Hp > 0 &&
                unit->m_MaxHp - unit->m_Hp > picked->m_MaxHp - picked->m_Hp) {
                picked = unit;
                *unitId = target.m_UnitId;
                *partsId = target.m_PartsId;
            }
        }
        return;
    }
    // One time in four the game's own pick stands, so that nobody can count on it.
    if (pce::adventure::Random(4) == 0) {
        return;
    }
    f32 best = Score(*attacker, *picked, work.m_Weapon) * 1.15f;
    for (s32 i = 0; i < work.m_TargetCount; i++) {
        const WeaponTarget& target = work.m_Targets[work.m_Order[i]];
        const BTLUNIT* unit = g_BattleWork->getUnit(target.m_UnitId);
        if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_PLAYER || unit->m_Hp <= 0) {
            continue;
        }
        const f32 score = Score(*attacker, *unit, work.m_Weapon);
        if (score > best) {
            best = score;
            *unitId = target.m_UnitId;
            *partsId = target.m_PartsId;
        }
    }
}

bool pce_MayEnemyHeal(const BTLUNIT* unit) {
    if (!IsSmart(unit)) {
        return true;
    }
    for (const BTLUNIT* other : wld::btl::g_BattleWork->m_Units) {
        if (other != nullptr && other->m_Belong == unit->m_Belong && IsHurt(*other)) {
            return true;
        }
    }
    return false;
}

bool pce_CanItemFinish(const BTLUNIT* unit, const char* weaponName) {
    const wld::btl::data::WEAPON* const weapon = weaponName != nullptr ? wld::btl::data::GetWeapon(weaponName) : nullptr;
    if (!IsSmart(unit) || weapon == nullptr || weapon->m_DamageFunction == nullptr) {
        return false;
    }
    for (const BTLUNIT* other : wld::btl::g_BattleWork->m_Units) {
        if (other != nullptr && other->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER && other->m_Hp > 0 &&
            static_cast<s64>(weapon->m_RawPower[0]) >= other->m_Hp) {
            if (getenv("PCE_FOES_LOG") != nullptr) {
                fprintf(stderr, "[foes] unit %d uses %s now: unit %d has %d HP\n", unit->m_Id, weapon->m_Name, other->m_Id, other->m_Hp);
            }
            return true;
        }
    }
    return false;
}
