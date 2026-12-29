#pragma once
// What the game tells and asks a fight between two sides of players (features/versus). Without one each changes nothing.

#include "types.h"

namespace wld {
namespace btl {
class CommandWork;
namespace data {
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
class UNITPARTS;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The battle's sequence is about to run for a frame: the turn may pass to the other side. */
void pce_VersusFrame();
/** Whether the side that acts stands on the right of the stage: its commands come up there. */
bool pce_VersusHasRightTurn();
/** Whether the battle's own enemies stay away. */
bool pce_VersusHasNoFoes();
/** A hit of `attacker` lands on `target`: whether the other side's player has guarded goes into the action command work. */
void pce_VersusGuard(const wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target, wld::btl::data::WEAPON* weapon);
/** Whether `status` can never take hold of `unit`: a player's fighter can't be frightened or blown out of the match. */
bool pce_VersusResists(const wld::btl::unit::BTLUNIT* unit, s32 status);
/** `attacker` stops somebody for `turns` turns: how many they are. */
s32 pce_VersusStopTurns(const wld::btl::unit::BTLUNIT* attacker, s32 turns);
/** A command is being chosen: the computer may have settled on one, or its time is up. */
void pce_VersusCommand(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit);
/** Whether the action command of the unit that acts plays itself: 1, or 0 when it must not; -1: as the settings say. */
int pce_VersusPlaysCommand();
/** What the hands that play an action command press (BTLPAD_*, and the stick): true when it goes to the computer's own controller. */
bool pce_VersusTakesHands(u32 keys, f32 x, f32 y);
/** The Showstopper is about to strike with a chance of `rate` in 100: by the rules it takes that much of a third of the HP instead. */
void pce_VersusShowstopper(wld::btl::data::WEAPON* weapon, s32 rate);
/** That damage, by its name in data::GetDamageFunction. */
extern const char* const pce_VERSUS_SHOWSTOPPER;
s32 pce_GetShowstopperPower(wld::btl::unit::BTLUNIT* attacker, wld::btl::data::WEAPON* weapon, wld::btl::unit::BTLUNIT* target,
                            wld::btl::unit::UNITPARTS* part);
