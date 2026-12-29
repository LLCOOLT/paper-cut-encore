#pragma once
// Playing the partner, Luigi or a companion in the host's game (online_seats.cpp).

namespace pce {
namespace online {

/** A guest who sees the host's game with the host's camera and plays nobody, in battles neither. */
const int WATCHER = 5;

/** Which character of the host's game the player in this place of the room has: 1 Mario, 2 the partner or Luigi, 3 and 4 the others';
 * WATCHER: he only watches; 0: a Mario of his own, and the host as long as he has Mario. */
int GetCharacter(int seat);
/** This player asks the host for one; one that somebody has is a question to the host. 0: his own Mario again. */
void AskCharacter(int character);
/** The host trades places with a player who has one: that is how Mario is given away and taken back. */
bool TradeWith(int seat);
/** A guest gets one by himself when he comes into the host's adventure, unless this is on. */
bool WantsOwnMario();
void SetWantsOwnMario(bool isWanted);
/** Whether this player's own Mario is away because he plays somebody in the host's game, whom the camera is with. */
bool IsRiding();
/** The host: the place in the room of who works the talk, the list or the page that is up: whoever's character began it, else who plays
 * Mario. 0: the host himself, or nobody of the room. */
int GetChooserSeat();
/** The host: whether anybody does that here, so that they need his camera all the time. */
bool HasRiders();

}  // namespace online
}  // namespace pce
