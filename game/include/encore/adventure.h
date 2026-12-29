#pragma once
// The places in the game where the adventure options (features/challenges, features/difficulty and others) change something.
// With every option at its default each of them gives back what it was given.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld
namespace wld {
namespace btl {
namespace data {
struct BattleGroupData;
struct WEAPON;
}  // namespace data
struct BattleSetData;
struct WeaponTargetWork;
}  // namespace btl
}  // namespace wld
namespace math {
class Vec3;
}  // namespace math
namespace pouch {
struct PouchData;
}  // namespace pouch

/** Called by the main loop after each frame. */
void pce_AdventureFrame();

// --- a battle's units and hits ---

/** The most HP of a unit that enters a battle, `hp` by its data. */
s32 pce_GetUnitMaxHp(const wld::btl::unit::BTLUNIT* unit, s32 hp);

/** The damage of a hit, once everything else is worked out. `isGuarded`: the action command took its 1 off, or will. */
s32 pce_ChangeDamage(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage, bool isGuarded);

/** Whether a guard takes its 1 off only after the difficulty has changed the damage (pce_ChangeDamage does it then). */
bool pce_IsGuardLate(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target);

/** What came of a guard, one of ac::DFACRESULT_*. */
s32 pce_ChangeGuardResult(s32 result);

/** How many levels harder than usual the action commands of `unit` are. */
s32 pce_GetCommandLevelAdded(const wld::btl::unit::BTLUNIT* unit);

/** Whether the battle's command for items is shut. */
bool pce_AreBattleItemsShut();
/** The label of what is said for a grey command: `own`, or that Legend's items are used up when it is that one. */
const char* pce_GetItemsShutMessage(const char* own);

/** Whether running from a battle with these BATTLESET_FLAG_* is shut. */
bool pce_IsEscapeShut(u32 flags);

/** Whether the partner (pouch::PARTY_*) may fight. */
bool pce_MayPartnerFight(s32 partner);

/** A unit has entered the battle; its script's first event comes after this. */
void pce_UnitEntered(wld::btl::unit::BTLUNIT* unit);

/** The weapon `attacker` (or null) hits `target` with: `weapon`, or a copy with something added that lasts until the next hit. */
wld::btl::data::WEAPON* pce_ChangeWeapon(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target,
                                         wld::btl::data::WEAPON* weapon);

/** The target an enemy goes for, once the game has picked one from `work`. */
void pce_ChangeEnemyTarget(const wld::btl::WeaponTargetWork& work, s32* unitId, s32* partsId);

/** Whether `unit` may use a healing item it holds now. */
bool pce_MayEnemyHeal(const wld::btl::unit::BTLUNIT* unit);

/** Whether attacks neither bring the scenery down nor set off the jets of the stage. */
bool pce_AreHazardsOff();

/** Whether a match lost in the Glitz Pit takes nothing from Mario's rank. */
bool pce_KeepsPitRank();

/** Whether the audience may throw things now. */
bool pce_MayAudienceThrow();

/** The label of what Goombella says of `unit`, `label` by the game's data. */
const char* pce_ChangeTattle(const wld::btl::unit::BTLUNIT* unit, const char* label);

/** The star points `unit` gives when it is beaten, `points` by the game's rule. */
s32 pce_GetUnitStarPoints(const wld::btl::unit::BTLUNIT* unit, s32 points);

/** The star points a battle gives. */
s32 pce_ChangeStarPoints(s32 points);

// --- the field ---

/** The group of enemies that the field's enemy `enemy` leads to, `group` by the game's data. */
const wld::btl::data::BattleGroupData* pce_ChangeBattleGroup(const char* enemy, const wld::btl::data::BattleGroupData* group);

/** How much farther Mario's hammer reaches an enemy on each side, in the field's units. */
f32 pce_GetFirstStrikeReach();

/** Whether the crowd throws things all the time in this battle (a remixed boss's phase). */
bool pce_IsCrowdRowdy();

/** Whether the battle an enemy of the field leads to is won without being fought. */
bool pce_IsFightWonAtOnce(const wld::btl::BattleSetData& battle);

// --- the picture ---

/** Turns a place on the screen (-1 to 1) round when the scene is shown mirrored. Always true. */
bool pce_MirrorScreenPos(math::Vec3* screen);

/** Turns the left stick round when Mario walks in a mirrored world. `sticks`: left x, left y, right x, right y. */
void pce_MirrorStick(u32* hold, f32 (&sticks)[4]);

// --- Mario ---

enum { PCE_STAT_HP, PCE_STAT_FP, PCE_STAT_BP };

/** How far Mario's base HP and FP and his BP can rise. */
s32 pce_GetStatCap(s32 stat);

// --- files ---

/** The file select has read the file `slot` (0 to 3) into the pouch. */
void pce_FileRead(s32 slot);

/** A new game is in the pouch. `files` are the four save files, `hasData` says which there are. */
void pce_NewFile(const pouch::PouchData* files, const bool* hasData);

/** Why the file `slot` can't be played any more, a label; null when it can. */
const char* pce_GetFileOverText(s32 slot);

/** What the game over offers, a bit each: the last map, the last save, the title. */
u32 pce_ChangeGameOverChoices(u32 choices);
