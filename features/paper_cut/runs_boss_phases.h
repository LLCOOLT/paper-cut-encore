#pragma once
// The remixed bosses' two more phases, at 40 and 75 % of their HP: Paper Cut's (port/src/aurora/boss_rush2_aurora.c), for
// the remixed boss rush (features/boss_rush) and the story's bosses in Remix (features/remix).

#include <vector>

#include "wld/btl/unit/btlunit.h"

namespace pce {
namespace runs {

struct BossPhase {
    struct Status {
        int who;   // one of the boss's kinds, by its place
        int type;  // wld::btl::STATUS_*, -1 for none
        int turns, power;
    };
    struct Hit {
        int type, chance, turns, power;  // what the boss's attacks may leave from now on; type -1: nothing
    };
    struct Steer {
        int who;    // as above, -1 all of them
        int word;   // the number of BTLUNIT::m_UnitWork in which his own script keeps what he does next; -1: none
        int value;  // one that the script writes itself, so he only does sooner what he does anyway
    };
    Status status[2];
    const char* helpers[2];
    int helperCount;  // of the first; of the second there is one
    Hit hit;
    bool isPiercing;  // his attacks go through defense from now on
    bool isFalling;   // parts of the stage and what hangs above it fall
    bool hasJets;     // the stage's nozzles fire
    bool isRowdy;     // the crowd throws much more from now on
    Steer steer;
};
struct BossPhases {
    const char* kinds[3];  // the units that are the boss, by the game's names; the rest null
    int refill;            // the HP that his own script gives back in the course of the fight
    BossPhase phases[2];
};

const int REMIXED_BOSSES = 17;
/** In the order of the boss rush, then one that only the story has. */
extern const BossPhases BOSS_PHASES[REMIXED_BOSSES];

/** A phase's status at a tier, 1 normal to 3 expert: the higher ones make what is counted in points stronger, and expert longer. */
BossPhase::Status GetStatusAt(const BossPhase::Status& status, int tier);
/** In percent. */
int GetHitChanceAt(const BossPhase::Hit& hit, int tier);
/** Each frame of a remixed fight: Goombella's words of its boss and his colour are the remix's. Null: none is on. */
void SetFight(const BossPhases* fight, int tier);
/** What is said when phase 1 or 2 is reached, English as portTr takes it. */
const char* GetPhaseLine(const BossPhases& fight, int phase);
/** Phase 1 or 2 begins for `bosses`, in the order of the fight's kinds; null for one who isn't there. */
void Steer(const BossPhases& fight, int phase, const std::vector<wld::btl::unit::BTLUNIT*>& bosses);
/** After each turn of the enemies: what stays so in the phase (0 before the first). */
void KeepSteered(const BossPhases& fight, int phase, const std::vector<wld::btl::unit::BTLUNIT*>& bosses);
/** What the phase does to the stage and the crowd. Call it on the main thread, between two attacks. */
void StartHazards(const BossPhase& phase, int tier);

}  // namespace runs
}  // namespace pce
