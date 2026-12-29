#pragma once
// The party games of a room that are fights one after another (the raid, the boss rush): the host starts the mode, every game of the
// room goes into the same one, and their battles are shared (mode_battle.h). The host has Mario, the others his partner in turn, all
// with the host's things; each player's own file is back when the mode ends, as after any mode.

#include "net/bytes.h"
#include "types.h"

namespace pce {
namespace online {

/**
 * As a static of the mode's file: what the others have to know of what was asked for, and what they do with it. `isUnderWay`: for
 * somebody who came into the room since, or between two battles; nothing if he can't come into it now.
 * Without `pack` the mode has messages of its own (party_shows.cpp), and only who may start it is settled here.
 * `notice`: what a guest is told when it begins, in English; null: the words for party games.
 * `packFight` and `takeFight`: what the mode has counted in the fight that is on, for him.
 */
struct RoomMode {
    RoomMode(const char* id, Bytes (*pack)(bool isUnderWay), void (*take)(Reader& reader),
             Bytes (*packFight)() = nullptr, void (*takeFight)(Reader& reader) = nullptr, const char* notice = nullptr);
};

/** Whether the mode is one of these, and there is a room, whether somebody is in it yet or not. */
bool IsRoomMode(const char* id);
/** Why this player can't start one, in English; null: he is the host. */
const char* GetRoomModeRefusal();
/** The host has started this mode, and it is about to begin here. */
bool IsRoomModeAsked(const char* id);
/** The mode has newer values of the host's party than those it began with. */
void ForgetRoomModeParty();
/** The last mode here was one that this player came into late, and the battle he was on the way to was over first: he fought nothing, so
 * there are no results. He comes into the next one. */
bool IsRoomModeMissed();
/** The mode that is on is everybody's. */
bool IsRoomModeOn();
/** The next mode that this player starts in his room has `seat` for its enemies (dungeon_master); -1: nobody. */
void SetNextMaster(int seat);
/** The players in it; 1 outside of one. */
int GetRoomModePlayers();

/** Everybody down the Pit of 100 Trials, in the adventure that they share; null, or why not. */
const char* StartRoomPit();
/** A new bingo card for this player, or for everybody in his room, of which he is the host. */
void StartRoomBingo();

// What the kit of the modes tells (battle_kit.cpp).
/** The mode begins, on a copy of the player's file. */
void BeginRoomMode(const char* id);
/** Its next battle is about to. */
void BeginRoomModeBattle();
/**
 * The mode is in a room that everybody walks across for himself. Until it is over, whoever meets an enemy there leads that battle and
 * calls the others who are in the room, as in the shared adventure (battle.cpp); what he has after it, the others have as well.
 */
void SetRoomWalk(bool isOn);
bool IsRoomWalk();

}  // namespace online
}  // namespace pce
