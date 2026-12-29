#pragma once
// Playing together on one PC. docs/PLAYERS.md explains how the parts fit together.

#include "hid/base_pad.h"
#include "math/vector.h"
#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
namespace chr {
class Chr;
}  // namespace chr
namespace fld {
namespace party {
class Party;
}  // namespace party
namespace player {
class Player;
}  // namespace player
}  // namespace fld
}  // namespace wld

namespace linked {
struct Picture;
}  // namespace linked

namespace pce {
namespace hud {
class Canvas;
}  // namespace hud
namespace coop {

/** Players are counted from 0 here: 0 is player 1, who is always there and plays Mario. */
const int PLAYER_COUNT = 4;

/** What a player's controller holds, in the game's own buttons (hid::PAD_*), with what was pressed just now. */
const hid::BasePad& GetPlayerPad(int player);
/** Whether this player has joined and the controller is there. */
bool IsPlaying(int player);
/** How many play, player 1 with them. */
int GetPlayerCount();

/** Whether others may join (Multiplayer > Co-op). */
bool IsJoiningOn();
/** The settings page with the players is being drawn: A on a free controller joins. */
void SetPageUp();
/** `player` stops playing, as with plus and minus. */
void Leave(int player);

/** The controller of `player`, 1 to 3, by its place in pce/pads.h; -1: none. */
int GetPlayerController(int player);
/** `player` plays on this controller from now on, and whoever had it no longer does. False: there is no such one. */
bool SetPlayerController(int player, int pad);
/** For how many seconds the place of `player`, whose controller went away, is still kept; 0: it is there, or nobody has the place. */
int GetKeptSeconds(int player);
/** Two players trade their controllers, also player 1 (0) with his keyboard. False: one of them has none. */
bool TradeControllers(int player, int other);

/** Mario, or null outside the field. */
wld::fld::player::Player* GetMario();
/** Whether the field is up and Mario can walk. */
bool IsFieldFree();
/** Whether `player` walks their character now, apart from Mario's way. */
bool IsWalking(int player);
/**
 * The step `player` asks of a character at `from` with the stick, up to 1 long, for one whom no partner's states walk (Luigi of
 * features/brothers). It leads neither out of the picture nor too far from Mario.
 */
math::Vec3 GetStickWay(int player, const math::Vec3& from);
/** Where that character is. */
bool GetPlace(int player, f32 place[3]);
/** The top of `player`'s character on the field, Mario for player 1; false when nobody is to be seen. */
bool GetHead(int player, f32 place[3]);
/** The colour of `player`, 0xRRGGBBAA. */
u32 GetPlayerColor(int player);
/** Each frame: brings the characters of players 3 and 4 in and takes them out. */
void UpdateCompanions();
/** The partner (pouch::PARTY_*) whom player 3 or 4 has on the field, or 0; whether one of them has `id`. */
s32 GetCompanion(int player);
/** Whom the story sent along and this player walks (wld::fld::party::EXPARTY_*), or 0. */
s32 GetGuest(int player);
bool IsCompanion(s32 id);
/** Gives player 3 or 4 the partner `id` in place of theirs. */
void ChangeCompanion(int player, s32 id);
/**
 * Mario's partner and the companion of `player` change places at once, where they stand: the abilities are written for whoever is
 * Mario's partner to the game. False: one of them isn't on the field.
 */
bool ChangePlaces(int player);
/** Whether a companion has the partner's place for a move of its own. */
bool IsTrading();
/**
 * Whether `player` walks Mario's partner, or else whose companion (0: nobody's). As long as a trade of "Moves for all" lasts its player
 * has the partner's place, and whoever plays the partner has that player's.
 */
bool HasPartnersPlace(int player);
int GetCompanionPlace(int player);
/** The partner whom `player` walks on the field, and their character whoever it is (Luigi with him); null: none. */
wld::fld::party::Party* GetPartnerOf(int player);
wld::chr::Chr* GetBody(int player);
/** The figure of `player` while Peach or Bowser is played (interludes.cpp), and what it is in English; null: Mario is played, or none is there. */
wld::chr::Chr* GetInterludeFigure(int player);
/** Its tint: the colour, and in the last byte how much of it (of 255); 0: none. */
u32 GetInterludeTint(int player);
const char* GetInterludeName(int player);
/** B with nobody to talk to: a block or a switch in reach is hit, or an enemy struck first. False: there is nothing. */
bool Hit(int player);
/** Starts the talk of whoever stands nearest to `player`'s character, as if Mario stood there. `isAhead`: only who is in front of it. */
bool Talk(int player, bool isAhead);
/** What Luigi's own moves reach: a sign or a chest in front of him, what his hammer comes down on, a block over his head. */
enum BlowKind { BLOW_FRONT, BLOW_HAMMER, BLOW_BELOW };
bool Strike(int player, BlowKind kind, const math::Vec3& place);
/** Each frame: the buttons of the player whose character is picking an item up, for the box about it. */
struct GrabButtons {
    u32 hold = 0, trigger = 0, release = 0;
};
GrabButtons GetGrabButtons();
/** Whether an item's scene may still be about the character of one of players 2 to 4: he can't be taken off the map then. */
bool IsGrabbing();
/** Whether somebody on the map talks with Mario, or with a player who began it: those who are about stay in the picture. */
bool IsTalking();
/** Whether a text is up that a partner may be saying, of the place or as a hint: whoever says it has to stay until then. */
bool IsPartnerTelling();
/** Which of the players 2 to 4 began the talk that is on, or 0: he reads on and answers, too. */
int GetTalkPlayer();
/** Each frame: talks and changes of the partners on the field. */
void UpdateActions();
/** The button of the partner's ability (hid::PAD_X) as the players 2 to 4 have it, to be added to Mario's. */
struct AbilityButton {
    u32 hold = 0, trigger = 0, release = 0;
};
AbilityButton UpdateAbilityButton();

/** Whether a battle's turns are on. */
bool IsInTurn();
/** Whether a command is being chosen in Mario's side's turn, and no attack runs. */
bool IsChoosingCommand();
/** Who plays `unit`: 0 for Mario and for everything that no other player has. */
int GetPlayerOf(const wld::btl::unit::BTLUNIT* unit);
/** Four fighters: whether `unit` is another partner beside Mario's, whose he is (or 0), and who has one. */
bool IsFighter(const wld::btl::unit::BTLUNIT* unit);
/** Whether `unit` is Mario's own partner while a fighter has his place, for whom he carries the flag of one who isn't there. */
bool IsWaitingPartner(const wld::btl::unit::BTLUNIT* unit);
int GetFighterPlayer(const wld::btl::unit::BTLUNIT* unit);
bool HasFighter(int player);
/** Own partners: what a player has. The order is that of the words in the save (own_partners.cpp). */
struct Stats {
    s32 level, points, hp, maxHp, fp, maxFp, bp;
};
bool HasOwnPartners();
Stats GetStats(int player);
/** The first player with a companion on the field: 1 (player 2) with partners of their own, 3 in Brothers mode, else 2. */
int GetFirstCompanionPlayer();
/** Whether Mario plays and hasn't met any partner: the players 2 to 4 have lent ones then. */
bool HasNobodyYet();
/** The partner `unit` of this battle is `player`'s, with the player's HP and FP (nothing without own partners). */
void GiveOwnStats(wld::btl::unit::BTLUNIT* unit, int player);
/** Puts the badges on the partner `unit` that `player` has chosen for him (nothing without the option). */
void WearOwnBadges(wld::btl::unit::BTLUNIT* unit, int player);
/** Whose own partner `unit` is, or 0. */
int GetOwnPlayer(const wld::btl::unit::BTLUNIT* unit);
/** Each frame: at the end of a battle, hands back what the fighters are and have left. */
void UpdateFighters();
/** Who plays the enemies (features/dungeon_master), or 0. */
int GetDungeonMaster();
const int NOBODY = -1;
/** The enemies are `player`'s for a mode, or NOBODY's, whatever the option says; 0: no longer. */
void LendEnemies(int player);
/** Who is to play the enemies by the option or a mode, there or not; 0: nobody. */
int GetEnemiesPlayer();
/** Who chooses and plays the action commands now. */
int GetTurnPlayer();
/** The pulse of Paper Cut's "Controller haptics" (PORT_HAPTICS_*), on the controller of the one who is to press. */
void TellController(int player, int kind);
/** Each frame: what the players without a character in the battle do in the crowd. */
void UpdateCrowd();
/** What somebody in the crowd does, in the order of the buttons A, B, X, Y, up and down. */
enum CrowdAct { CROWD_CHEER, CROWD_BOO, CROWD_CLAP, CROWD_JUMP, CROWD_WAVE, CROWD_LAUGH };
void ActInCrowd(CrowdAct act);
/** Throws a gift at who needs it most, or a rock at the first enemy; false: it isn't the time, or nobody can have it. */
bool ThrowFromCrowd(bool isRock);
/** The unit that `player` aims at from the crowd, or -1. */
s32 GetCrowdTarget(int player);
/** What a player's throw does where it lands; false: he can't have it any more. */
bool LandThrow(int player, s32 target, bool isRock);
/** The Toads that the players in the crowd are (seats.cpp). Each frame of a battle: `player`'s sits there or goes. */
void UpdateSeat(int player, bool isIn);
void ForgetSeats();
/** False: the player has no Toad (a stage without an audience, or a full house). */
bool ActInSeat(int player, CrowdAct act);
bool ThrowFromSeat(int player, s32 target, bool isRock);
/** The point over the head of the player's Toad, as the units' places are; false: there is none. */
bool GetSeatHead(int player, f32 place[3]);
/** Luigi's head after the game's picture `name` of Mario's ("cmn/Unit_Status/..", allies.cpp), or null. */
const ::linked::Picture* GetLuigiHead(const char* name);
/** The small one of the status bar, for what is drawn by hand. */
bool DrawLuigiHead(hud::Canvas& canvas, f32 x, f32 y, f32 size);

}  // namespace coop
}  // namespace pce
