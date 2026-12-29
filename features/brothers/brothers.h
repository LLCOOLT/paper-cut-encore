#pragma once
// Brothers mode: Luigi beside Mario. docs/PLAYERS.md explains how he gets his turns.

#include <string>

#include "types.h"
#include "wld/btl/ac.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace pce {
namespace brothers {

using wld::btl::unit::BTLUNIT;

/** Brothers mode is on, in a battle or on the field; player 2 is Luigi then. */
bool IsOn();
/** Luigi takes the partner's place and pays with Mario's FP. */
bool IsPartner();
/** Luigi in this battle, or null. */
BTLUNIT* GetLuigi();
bool IsLuigi(const BTLUNIT* unit);
/** Whether his unit of the battle is being made just now: its model gets Luigi's look (features/play_as/looks.cpp). */
bool IsComing();
/** The brother of `unit`, or null when `unit` is none of the two or Luigi isn't there. */
BTLUNIT* GetBrother(const BTLUNIT* unit);
/** Whether Luigi is the one whom the game takes for Mario now. */
bool IsLuigiActive();
/** Luigi's figure on the field is there and seen: `place` (or null) gets where he stands. */
bool GetFigure(f32 place[3]);
/** His figure, also when it is the story's own Luigi; null: none is there. */
wld::chr::Chr* GetFigureChr();
/** The floor under `place`, looked for from a step above it and `deep` below. */
bool FindFloor(const math::Vec3& place, f32 deep, f32* floor);
/** How far the floor under `place` has moved in the last frame, for one who stands on it: a platform takes him along. */
math::Vec3 GetFloorMove(const math::Vec3& place);
/** Whether nothing stands in the way of a step, and there is a floor to come down on. */
bool CanStep(const math::Vec3& place, const math::Vec3& step);
/** Luigi on the field, walked by player 2, comes down on something: he bounces off it. False: he doesn't come down. */
bool Bounce();
/** The strike from the field was his: he is Mario to the battle for the first strike. False: he isn't there. */
bool StrikesFirst();
/** His HP and FP between the battles, and the most that he can have. */
void GetRest(s32* hp, s32* maxHp, s32* fp, s32* maxFp);
/** Mario is given `hp` and `fp` on the field, as much as he can take or not: Luigi gets as many. Called after Mario has them. */
void Heal(s32 hp, s32 fp);
/** Luigi in the partner's place, and the partner is out for a while: it goes back at once. False: it isn't out, or is busy. */
bool SendPartnerBack();
/** Whether his FP are his own, not Mario's. */
bool HasOwnFp();
/**
 * How many of the badge `id` are to be added to those that Mario wears, `granted` without him. Luigi as the partner has moves of his
 * own, as every partner, so while he acts Mario's jump and hammer badges are none of his: the sum is then what he has.
 */
s32 CountMoveBadge(const char* id, s32 granted);
/** `run` is called as a turn begins, when it is known which of the two acts. */
void OnActive(void (*run)());
/** Whether the two have attacks together. */
bool HasAttacks();

// For features/coop, at the places of the battle that it is called from.
/** A battle begins; `partyKind` is the partner to enter. */
void Begin(std::string* partyKind);
void Enter();
void UnitMoves(const BTLUNIT* unit);
/** The highest HP and FP have been worked out for a brother who isn't Mario to the game just now. */
void Revise(BTLUNIT* unit);
/** Makes `unit`, if he is the brother who isn't, Mario to the game, with his guard times; `before` gets who was. */
bool Swap(const BTLUNIT* unit, BTLUNIT** before);
void SwapBack(BTLUNIT* before);
void Guard(wld::btl::ACWork* ac);
/** The battle is over; `isLost`: with a game over. */
void Finish(bool isLost);

}  // namespace brothers
}  // namespace pce
