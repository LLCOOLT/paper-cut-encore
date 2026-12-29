// Remix's bosses: the story's bosses change twice as they are hurt (paper_cut/runs_boss_phases.h). At 40 % and at 75 % of
// their HP a notice says what is coming; it comes when the next turn begins. Until then no hit takes more from the boss, so
// that no change is skipped. The bosses' own scripts decide which moves they make and when, and aren't changed.
#include "bosses.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "encore/adventure.h"
#include "paper_cut/runs_boss_phases.h"
#include "port/remix2.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"

extern "C" void portCoopNoticeBattle(const char* text, int made);

namespace pce {
namespace remix {
namespace {

using namespace wld::btl;

// The share of its HP a boss has lost as each change comes, in percent.
const s32 LINES[2] = {40, 75};
const s32 HELPERS_MAX = 3;

/** The boss fight that runs now. */
struct Running {
    const runs::BossPhases* fight = nullptr;
    std::vector<s32> bosses;  // the units' places in the battle, -1 for one that isn't there
    s32 pool = 0;             // the HP to be taken in the whole fight
    s32 lost = 0;             // of them, up to the last frame
    s32 hp = 0;               // the bosses' HP in the last frame
    s32 told = 0;             // how many changes have had their banner
    s32 done = 0;             // how many have come
    s32 turn = 0;             // of the last banner
    s32 keptTurn = -1;        // the turn in which what stays in a phase was seen to
};
Running s_Running;
bool s_IsLooked = false;  // whether this battle has been looked at

bool IsOn() { return portRemix2Bosses() != 0 && adventure::IsOwnFile() && !adventure::IsLesson(); }

BTLUNIT* GetBoss(size_t place) {
    const s32 id = place < s_Running.bosses.size() ? s_Running.bosses[place] : -1;
    BTLUNIT* unit = id >= 0 ? g_BattleWork->m_Units[id] : nullptr;
    // Another unit may have taken the place of one that has gone.
    return IsKind(unit, s_Running.fight->kinds[place]) ? unit : nullptr;
}

s32 GetHp() {
    s32 hp = 0;
    for (size_t i = 0; i < s_Running.bosses.size(); i++) {
        const BTLUNIT* unit = GetBoss(i);
        hp += unit != nullptr ? std::max(0, unit->m_Hp) : 0;
    }
    return hp;
}

void Look() {
    s_IsLooked = true;
    s_Running = Running();
    if (!IsOn()) {
        return;
    }
    for (const runs::BossPhases& fight : runs::BOSS_PHASES) {
        Running running;
        for (const char* kind : fight.kinds) {
            if (kind == nullptr) {
                break;
            }
            s32 found = -1;
            for (s32 id = 0; id < UNIT_MAX && found < 0; id++) {
                const BTLUNIT* unit = g_BattleWork->m_Units[id];
                if (IsKind(unit, kind) && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_Hp > 0) {
                    found = id;
                }
            }
            running.bosses.push_back(found);
        }
        if (running.bosses[0] >= 0) {
            running.fight = &fight;
            s_Running = running;
            s_Running.hp = GetHp();
            s_Running.pool = s_Running.hp + fight.refill;
            fprintf(stderr, "[adventure] remix: boss fight %s, %d HP%s\n", fight.kinds[0], s_Running.pool,
                    IsHard() ? " (hard)" : "");
            return;
        }
    }
}

s32 GetLost() { return s_Running.lost + std::max(0, s_Running.hp - GetHp()); }

/** How much must be lost before the change `number` comes. */
s32 GetLine(s32 number) { return std::max(1, s_Running.pool * LINES[number] / 100); }

/** A free place among the enemies, with room on both sides; false when there is none. */
bool FindPlace(f32* x) {
    for (f32 place = 40.0f; place <= 200.0f; place += 10.0f) {
        const bool isFree = std::none_of(std::begin(g_BattleWork->m_Units), std::end(g_BattleWork->m_Units), [&](const BTLUNIT* unit) {
            return unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_Hp > 0 &&
                   std::abs(unit->m_HomePosition.get_x() - place) < 25.0f;
        });
        if (isFree) {
            *x = place;
            return true;
        }
    }
    return false;
}

/** A helper of this kind joins the boss, as the game's own scripts let units join (btl::SpawnUnit). It needn't be beaten. */
void AddHelper(const char* kind) {
    // Assumed, not proven in the game: a unit of the area's groups can join a boss's battle as well.
    const data::ENTRYUNIT* own = FindUnit(kind);
    f32 x = 0.0f;
    if (own == nullptr || !FindPlace(&x)) {
        fprintf(stderr, "[adventure] remix: no helper %s\n", kind);
        return;
    }
    data::ENTRYUNIT entry = *own;
    entry.m_Position.set_x(x);
    entry.m_Position.set_z(-10.0f);
    BTLUNIT* unit = wld::btl::unit::BattleUnitEntry(&entry);
    if (unit == nullptr) {
        return;
    }
    // The battle's tables of items have a row for each unit of its group: a helper takes the last one and has no item.
    unit->m_PartyNumber = 7;
    unit->m_PossessionItem = "ITEM_NULL";
    unit->m_StolenItem = "ITEM_NULL";
    unit->m_Attribute |= wld::btl::unit::UNITATTR_Noncombatant;
    unit->m_MultiItemState = UNIT_MOVE_STATE_NORMAL;
    if (unit->m_Id >= 0 && unit->m_Id < UNIT_MAX) {
        s32* const order = g_BattleWork->m_UnitOrder;
        s32* const last = std::find(order, order + UNIT_MAX, -1);
        if (last != order + UNIT_MAX) {
            *last = unit->m_Id;
        }
    }
}

std::vector<BTLUNIT*> GetBosses() {
    std::vector<BTLUNIT*> bosses;
    for (size_t i = 0; i < s_Running.bosses.size(); i++) {
        bosses.push_back(GetBoss(i));
    }
    return bosses;
}

int GetTier() { return IsHard() ? 2 : 1; }

void Apply(const runs::BossPhase& phase) {
    for (const runs::BossPhase::Status& status : phase.status) {
        const runs::BossPhase::Status given = runs::GetStatusAt(status, GetTier());
        BTLUNIT* unit = given.type >= 0 ? GetBoss(static_cast<size_t>(given.who)) : nullptr;
        if (unit != nullptr && unit->m_Hp > 0) {
            unit->setStatus(given.type, given.turns, given.power);
        }
    }
    s32 count = 0;
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        count += unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_Hp > 0 &&
                         (unit->m_Attribute & wld::btl::unit::UNITATTR_Noncombatant) != 0
                     ? 1
                     : 0;
    }
    for (int i = 0; i < 2; i++) {
        for (int more = phase.helpers[i] == nullptr ? 0 : i == 0 ? phase.helperCount : 1; more > 0 && count < HELPERS_MAX; more--) {
            AddHelper(phase.helpers[i]);
            count++;
        }
    }
    runs::StartHazards(phase, GetTier());
}

void Update() {
    if (!adventure::IsInBattle()) {
        if (s_Running.fight != nullptr) {
            runs::SetFight(nullptr, 0);
        }
        s_IsLooked = false;
        s_Running = Running();
        return;
    }
    if (g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN) {
        return;
    }
    if (!s_IsLooked) {
        Look();
    }
    if (s_Running.fight == nullptr) {
        return;
    }
    runs::SetFight(s_Running.fight, GetTier());
    s_Running.lost = GetLost();
    s_Running.hp = GetHp();
    if (s_Running.hp <= 0) {
        return;
    }
    if (s_Running.told == s_Running.done && s_Running.told < 2 && s_Running.lost >= GetLine(s_Running.told)) {
        // (portCoopNotice is for the field: in a battle it shows nothing)
        portCoopNoticeBattle(runs::GetPhaseLine(*s_Running.fight, s_Running.told + 1), 0);
        fprintf(stderr, "[adventure] remix: %s\n", runs::GetPhaseLine(*s_Running.fight, s_Running.told + 1));
        s_Running.told++;
        s_Running.turn = g_BattleWork->m_Turn;
    }
    if (s_Running.done < s_Running.told && g_BattleWork->m_Turn > s_Running.turn) {
        s_Running.done++;
        Apply(s_Running.fight->phases[s_Running.done - 1]);
        runs::Steer(*s_Running.fight, s_Running.done, GetBosses());
    }
    if (s_Running.keptTurn != g_BattleWork->m_Turn) {
        s_Running.keptTurn = g_BattleWork->m_Turn;
        runs::KeepSteered(*s_Running.fight, s_Running.done, GetBosses());
    }
}
adventure::FrameFunction s_Update(Update);

bool IsRunningBoss(const BTLUNIT* unit) {
    for (size_t i = 0; s_Running.fight != nullptr && i < s_Running.bosses.size(); i++) {
        if (unit != nullptr && GetBoss(i) == unit) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool IsHard() { return portRemix2Bosses() >= 2 && IsOn(); }

bool IsBoss(const BTLUNIT* unit) {
    for (const runs::BossPhases& fight : runs::BOSS_PHASES) {
        for (const char* kind : fight.kinds) {
            if (kind != nullptr && IsKind(unit, kind)) {
                return true;
            }
        }
    }
    return false;
}

const TraitStatus* GetBossHit(const BTLUNIT* attacker, bool* isPiercing) {
    if (!IsRunningBoss(attacker)) {
        return nullptr;
    }
    // Accumulate piercing across every completed phase change, and keep the newest status hit.
    static TraitStatus s_Hit;
    bool hasHit = false;
    for (s32 i = s_Running.done - 1; i >= 0; i--) {
        const runs::BossPhase& phase = s_Running.fight->phases[i];
        *isPiercing = *isPiercing || phase.isPiercing;
        if (!hasHit && phase.hit.type >= 0) {
            s_Hit = {phase.hit.type, runs::GetHitChanceAt(phase.hit, GetTier()), phase.hit.turns, phase.hit.power};
            hasHit = true;
        }
    }
    return hasHit ? &s_Hit : nullptr;
}

s32 ChangeBossDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage) {
    if (damage <= 0) {
        return damage;
    }
    if (IsRunningBoss(target) && s_Running.done < 2) {
        return std::clamp(damage, 0, std::max(0, GetLine(s_Running.done) - GetLost()));
    }
    if (IsHard() && IsRunningBoss(attacker) && target != nullptr && target->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER) {
        return damage + 1;
    }
    return damage;
}

}  // namespace remix
}  // namespace pce
