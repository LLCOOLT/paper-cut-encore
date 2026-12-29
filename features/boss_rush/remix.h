#pragma once
// The remixed bosses: each gets two more phases, at 40 and 75 % of its HP. A phase is announced and begins after the
// enemies' turn. What each does: paper_cut/runs_boss_phases.h.

#include <string>
#include <utility>
#include <vector>

#include "battle_kit/setup.h"

namespace pce {

class Remix {
public:
    /** `boss` is its place in BOSSES, `strength` 0 to 2. */
    void Begin(size_t boss, int strength);
    /** The strength's HP and attack. */
    static void Strengthen(kit::Battle* battle, int strength);
    void Frame();
    void FinishBattle();
    void Hit(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target);
    /** Holds the damage back at the line of the next phase, so that none is skipped. */
    int Strike(wld::btl::unit::BTLUNIT* target, int damage);
    /** What the phase that last began does, in UTF-8; "" before the first. */
    const std::string& GetPhaseText() const { return m_PhaseText; }

private:
    /** Which of the boss's kinds the unit is; -1: it isn't the boss. */
    int GetPlace(const wld::btl::unit::BTLUNIT* unit) const;
    bool IsBoss(const wld::btl::unit::BTLUNIT* unit) const { return GetPlace(unit) >= 0; }
    void Enter(int phase);
    std::vector<wld::btl::unit::BTLUNIT*> GetBosses() const;
    void SyncPiercing(bool enable);

    size_t m_Boss = 0;
    int m_Strength = 0;
    int m_Phase = 0;    // 0 to 2
    int m_Pending = 0;  // the phase to enter after the enemies' turn; 0 none
    int m_Dealt = 0;    // the damage so far
    int m_Round = 0;
    bool m_IsPiercing = false;
    std::string m_PhaseText;
    std::vector<std::pair<int, int>> m_SavedDef;  // (unitId, DEFENCE_NORMAL) while enemy acts with piercing
};

}  // namespace pce
