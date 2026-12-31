#pragma once
// The bingo card (port/party.h) as the game's own menus and the players' room use it.

namespace pce {
namespace bingo {

/** Marks what the player's file has reached already, at once. */
void Check();

/**
 * The room the player is in plays lockout: everyone on the card of `seed`, each square for whoever reaches it first. The host
 * calls it with the code of the card that is on or a new one, and every guest with the host's; without a room it is a new card.
 * `isTeam`: one card for the host's adventure, which everybody fills. A card that is on already keeps its squares.
 */
void StartTogether(const char* seed, bool isTeam);

/** Whether the file in play marks the card: the host's adventure only marks its team's, and a guest's own file only his own. */
bool IsCardOfFile();

}  // namespace bingo
}  // namespace pce
