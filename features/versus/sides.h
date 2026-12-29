#pragma once
// The two sides of a versus fight: Mario and his partners against Luigi and his, each with the game's own menus, moves and guards.
//
// The game knows one side of players: its units belong to BTL_BELONG_PLAYER, they act in the player's phase, and their level, badges
// and items are the pouch's. So whoever acts is that side to it: before Luigi's side has its turn, the two change places in all
// of this, and after it they change back. On the stage each stays where he is.

#include <string>

#include "loadouts.h"
#include "types.h"

namespace wld {
namespace btl {
class ACWork;
namespace data {
struct ENTRYUNIT;
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace pce {
namespace versus {

const int SIDE_MARIO = 0, SIDE_LUIGI = 1;

/** The next battle has two sides of players: Mario's belongings are the pouch's already, here are Luigi's. */
void Prepare(const Belongings& luigi, const char* marioPartner, const char* luigiPartner, bool isComputer);
/** No more battles with two sides. The pouch is Mario's again. */
void Finish();

/** The battle that is on, or about to begin, has two sides. */
bool HasSides();
/** Whose turn it is. */
int GetActingSide();
/** The side of `unit`; -1: neither, such as the game's own helpers. */
int GetSideOf(const wld::btl::unit::BTLUNIT* unit);
/** The hero of `side`, and the partner who is out for it; null: there is none. */
wld::btl::unit::BTLUNIT* GetHero(int side);
wld::btl::unit::BTLUNIT* GetPartner(int side);
/** Whether `unit` is Luigi, who is a unit of Mario's kind. */
bool IsLuigi(const wld::btl::unit::BTLUNIT* unit);
/** Luigi's unit is being made and wants his looks. */
bool IsLuigiComing();
/** The computer has this side. */
bool IsComputers(int side);
/** The star power of `side`, in hundredths, and how much of it there can be; `gain` is added to it. */
s32 GetStarPower(int side, s32* most = nullptr);
void AddStarPower(int side, s32 gain);

/** What the battle tells: who opens it on Mario's side (true: it is ours to say), and that Mario's side is on the stage. */
bool ChoosePartner(std::string* kind);
void Enter();
/** A player's unit enters while Luigi's side has the place of the players: he stands on the right. */
wld::btl::data::ENTRYUNIT* Mirror(wld::btl::data::ENTRYUNIT* entry, wld::btl::data::ENTRYUNIT* own);
/** The guards of the side that doesn't act, once a frame. */
void Guard(wld::btl::ACWork* ac);

/**
 * From here on `target`, who doesn't act, is one of the game's players, as its guards and damage want it. True: that has changed
 * something, and EndDefence is to be called. For pce_CoopTarget, which the game has around each hit.
 */
bool BeginDefence(const wld::btl::unit::BTLUNIT* target);
void EndDefence();

/** The fight ends now, `winner`'s: the other side is gone, or another game has told how it ended. */
void EndBattle(int winner);

/** The room's players have the sides: `side` is this game's own, -1 for one who looks on. Until the next Prepare. */
void SetOnline(int side);
bool IsOnline();
/** A player of this computer has `side`. */
bool IsHere(int side);

/** Told when the side that acts changes; `side` is the one that acts now. */
void OnTurn(void (*run)(int side));

}  // namespace versus
}  // namespace pce
