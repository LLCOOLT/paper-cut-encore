#pragma once
// What the runs share (the Pit of 1000 Trials, time trials, field trials, the Paper Tower). Outside of a run every
// function here leaves the game as it is.

#include <string>
#include <vector>

#include "math/vector.h"
#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** Called by the main loop after each frame. */
void pce_RunsFrame();

/** A unit has got its HP from its data: the run's enemies get theirs scaled. */
void pce_RunsUnitEntry(wld::btl::unit::BTLUNIT* unit);

/** The first turn is about to begin: the run's rules take hold. */
void pce_RunsFirstTurn();

/** The damage of an attack, scaled when one of the run's enemies hits Mario or his partner. */
s32 pce_RunsDamage(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage);

/** The time that is left of the window for a guard and for a counter; a rule may close either. */
void pce_RunsGuard(f32* guardTime, f32* counterTime);

namespace pce {
namespace runs {

/** Where the figure of a recorded run was, and when, in milliseconds from the run's start. */
struct FigureStep {
    s32 time;
    std::string map;
    f32 x, y, z, direction;
    u8 hero = 0;  // who was played in Mario's place, PORT_PLAY_AS_*
    u8 pose = 0;  // PORT_ECHO_POSE_*
};
/** What Mario does now, for a FigureStep; `last` is where he was at the step before. */
u8 ReadPose(const math::Vec3& now, const math::Vec3& last);
/** The figure goes its way from now on, in every room of the game, until EndFigureRace (features/replays). */
void BeginFigureRace(const std::string& name, const std::vector<FigureStep>& steps);
void EndFigureRace();

// For the runs in C++, what the scripts have under the same names.

/** The enemies' HP and attack in percent, and the rules, one bit each (battle.cpp has their order). Forgotten with the mode. */
void SetFoes(int hpPercent, int attackPercent, u32 rules);
/** One of the ordinary battles of `area` whose name begins with `start`, by `number`; it has to be fought next. */
std::string ChooseBattle(const std::string& area, const std::string& start, int number);
/** Keeps what Mario has, with two numbers, in the save folder under `name`. */
bool KeepRun(const std::string& name, int first, int second);
/** Number `index` of the kept run; -1 when none is kept. */
int GetKept(const std::string& name, int index);
/** Gives Mario what he had. Only in a mode, which puts the player's own things back afterwards. */
bool TakeKept(const std::string& name);
void DropKept(const std::string& name);

}  // namespace runs
}  // namespace pce
