#pragma once
// Battles that play themselves: for the player who wants that (features/auto_battle), and for unattended runs of the story.
// For those, every part is off unless its variable is set:
//
//   PCE_AUTO_BATTLE=1   Mario's and the partner's commands are chosen and entered with controller 1's buttons, the action
//                       commands are played, messages and level-ups are passed. (2: every action command is printed too;
//                       3: every attack on our side meets a superguard; 4: no action command and no guard is entered.)
//   PCE_GOD=1           our side takes no damage, and its HP and FP are full.
//   PCE_GOD_POWER=k     our hits do k times the damage and at least k, whatever the defence; a part that is made not to
//                       take damage still takes none.
//   PCE_BATTLE=a,b,..   starts these battles (the names of the battle groups) one after another as soon as Mario can walk
//                       on a map with a character on it, then ends the game: tools/battle.py.
//   PCE_STAR_POINTS=n   the star points before each of these battles; 99 makes each end with a level-up.
//
// "[battle] ..." lines tell how a battle goes; "[battle] STUCK ..." when nothing happens for a minute.

#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
class UNITPARTS;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** One frame of all of it, on the game's main thread after the frame. */
void pce_BattleFrame();

/** Starts the battle called `name` with the map's first character; a loss leads back to the field. False: it can't. */
bool pce_StartBattle(const char* name, bool isLossFinal = false);

/** The next battle of pce_StartBattle opens with this FIRSTATTACK_*. */
void pce_SetFirstStrike(s32 kind);

/** Changes PCE_AUTO_BATTLE, PCE_GOD and PCE_GOD_POWER while the game runs. */
void pce_SetBattlePlayer(int autoBattle, bool god, int power);

/** The battle that plays itself uses the weapon with this in its name whenever it can; "": whatever is best. */
void pce_SetBattleWish(const char* weapon);

/** Whether a battle is up (the field's player leaves the buttons alone then). */
bool pce_IsBattleOn();

/** Presses A as TimingAResult is about to look for it: only the game's scripts know when that is. */
void pce_BattlePressTimingA();

/** Opens the window of the guard, or of the counter where a lesson wants that, as an attack on `unit` lands. */
void pce_BattleGuardInTime(wld::btl::unit::BTLUNIT* unit, f32* guardTime, f32* counterTime);

/** The damage a hit of `weapon` does, by PCE_GOD_POWER (BattleCheckDamage). `result` is BattleCalculateDamage's. */
s32 pce_BattleBoostDamage(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target,
                          wld::btl::unit::UNITPARTS* part, wld::btl::data::WEAPON* weapon, s32 damage, u32* result);

/** Takes the damage off a hit on our side, by PCE_GOD (BattleDamageDirect). */
void pce_BattleGuardDamage(wld::btl::unit::BTLUNIT* target, s32* damage, s32* fpDamage);
