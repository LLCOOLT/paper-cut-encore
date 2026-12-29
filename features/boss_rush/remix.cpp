#include "remix.h"

#include <algorithm>
#include <cstring>

#include "framework/package.h"
#include "paper_cut/runs_boss_phases.h"
#include "port/tr.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"

namespace pce {
namespace {

using namespace kit;
namespace btl = wld::btl;
using btl::unit::BTLUNIT;

}  // namespace

void Remix::Strengthen(Battle* battle, int strength) {
    static const int s_Hp[] = {100, 130, 170};
    battle->hp = battle->hp * s_Hp[strength] / 100;
    battle->extraAttack += strength;
}

void Remix::Begin(size_t boss, int strength) {
    SyncPiercing(false);
    *this = Remix();
    m_Boss = boss;
    m_Strength = strength;
}

void Remix::FinishBattle() {
    SyncPiercing(false);
    runs::SetFight(nullptr, 0);
}

int Remix::GetPlace(const BTLUNIT* unit) const {
    const runs::BossPhases& boss = runs::BOSS_PHASES[m_Boss];
    for (int i = 0; i < 3 && boss.kinds[i] != nullptr; i++) {
        if (IsOfKind(unit, boss.kinds[i])) {
            return i;
        }
    }
    return -1;
}

void Remix::SyncPiercing(bool enable) {
    if (btl::g_BattleWork == nullptr) {
        m_SavedDef.clear();
        return;
    }
    if (enable) {
        if (!m_SavedDef.empty()) {
            return;
        }
        for (BTLUNIT* unit : btl::g_BattleWork->m_Units) {
            if (unit == nullptr || unit->m_Belong != btl::unit::BTL_BELONG_PLAYER || unit->m_Parts == nullptr) {
                continue;
            }
            m_SavedDef.push_back({unit->m_Id, unit->m_Parts->m_Defence[btl::unit::DEFENCE_NORMAL]});
            unit->m_Parts->m_Defence[btl::unit::DEFENCE_NORMAL] = 0;
        }
    } else if (!m_SavedDef.empty()) {
        for (const auto& pair : m_SavedDef) {
            if (pair.first >= 0 && pair.first < btl::UNIT_MAX) {
                BTLUNIT* unit = btl::g_BattleWork->m_Units[pair.first];
                if (unit != nullptr && unit->m_Parts != nullptr) {
                    unit->m_Parts->m_Defence[btl::unit::DEFENCE_NORMAL] = pair.second;
                }
            }
        }
        m_SavedDef.clear();
    }
}

int Remix::Strike(BTLUNIT* target, int damage) {
    if (m_Phase == 2 || !IsBoss(target)) {
        return damage;
    }
    int hp = runs::BOSS_PHASES[m_Boss].refill;
    for (const BTLUNIT* enemy : GetEnemies(true)) {
        hp += IsBoss(enemy) ? enemy->m_MaxHp : 0;
    }
    const int line = m_Phase == 0 ? (hp * 40 + 99) / 100 : (hp * 75 + 99) / 100;
    // A phase that is announced has to begin before there can be another.
    const int held = m_Pending != 0 ? 0 : std::max(0, std::min(damage, line - m_Dealt));
    m_Dealt += held;
    if (m_Pending == 0 && m_Dealt >= line) {
        m_Pending = m_Phase + 1;
        m_PhaseText = portTrGame(runs::GetPhaseLine(runs::BOSS_PHASES[m_Boss], m_Pending));
        const std::string old = "The Shadow Sirens'";  // (Paper Cut's English; the other languages have this game's name for them)
        if (m_PhaseText.compare(0, old.size(), old) == 0) {
            m_PhaseText.replace(0, old.size(), "The Three Shadows'");
        }
        // (told by the run's own line at the bottom of the picture: portBossRush2Telegraph)
    }
    return held;
}

void Remix::Frame() {
    runs::SetFight(&runs::BOSS_PHASES[m_Boss], m_Strength + 1);
    const int round = GetResult().rounds;
    const bool isNewRound = round != m_Round;
    m_Round = round;
    if (isNewRound && m_Pending != 0) {
        Enter(m_Pending);
    }
    if (isNewRound) {
        runs::KeepSteered(runs::BOSS_PHASES[m_Boss], m_Phase, GetBosses());
    }
    // Steer piercing attacks while the boss acts during a piercing phase.
    SyncPiercing(m_IsPiercing && IsEnemyActing());
}

std::vector<BTLUNIT*> Remix::GetBosses() const {
    std::vector<BTLUNIT*> bosses(3, nullptr);
    for (BTLUNIT* enemy : GetEnemies()) {
        const int place = GetPlace(enemy);
        if (place >= 0 && bosses[static_cast<size_t>(place)] == nullptr) {
            bosses[static_cast<size_t>(place)] = enemy;
        }
    }
    return bosses;
}

void Remix::Enter(int phase) {
    m_Phase = phase;
    m_Pending = 0;
    const runs::BossPhase& data = runs::BOSS_PHASES[m_Boss].phases[phase - 1];
    m_IsPiercing = m_IsPiercing || data.isPiercing;
    for (const runs::BossPhase::Status& status : data.status) {
        const runs::BossPhase::Status given = runs::GetStatusAt(status, m_Strength + 1);
        for (BTLUNIT* enemy : GetEnemies()) {
            if (given.type >= 0 && GetPlace(enemy) == given.who) {
                GiveStatus(enemy, given.type, given.turns, given.power);
            }
        }
    }
    for (int i = 0; i < 2; i++) {
        if (data.helpers[i] == nullptr) {
            continue;
        }
        for (int count = i == 0 ? data.helperCount + (m_Strength == 2 ? 1 : 0) : 1; count > 0; count--) {
            AddEnemy(data.helpers[i]);
        }
    }
    runs::StartHazards(data, m_Strength + 1);
    runs::Steer(runs::BOSS_PHASES[m_Boss], phase, GetBosses());
}

void Remix::Hit(BTLUNIT* attacker, BTLUNIT* target) {
    if (m_Phase == 0 || !IsBoss(attacker)) {
        return;
    }
    // What the second phase's hits do stays in the third.
    for (int i = 0; i < m_Phase; i++) {
        const runs::BossPhase::Hit& hit = runs::BOSS_PHASES[m_Boss].phases[i].hit;
        // Not sure: that a status given at the moment of the damage shows its picture like one of the game's own hits.
        if (hit.type >= 0 && Draw(100) < runs::GetHitChanceAt(hit, m_Strength + 1)) {
            GiveStatus(target, hit.type, hit.turns, hit.type == btl::STATUS_SOFT ? -hit.power : hit.power);
        }
    }
}

}  // namespace pce
