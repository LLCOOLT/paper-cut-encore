#pragma once
// A battle of a mode that every game of the room runs by itself, shared like those of the adventure (battle.cpp), but without an
// invitation: all of them come to it anyway. The host leads. For features/versus
// and the modes of room_mode.h.

#include "net/bytes.h"
#include "types.h"

namespace pce {
namespace online {

struct ModeBattle {
    u32 id = 0;           // the same in every game, and another one for each battle
    u32 seed = 0;         // of its random numbers
    bool hasSides = true;   // two sides of players: who has Mario's and who Luigi's, as seats in the room
    int seats[2] = {0, 1};
    u32 absent = 0;         // a bit for each seat that doesn't take part (known to the host)
    int master = -1;        // who plays the enemies (dungeon_master), a seat; -1: nobody
    bool isLate = false;    // it is on already, and this game comes in at the start of its next turn
    // What the mode counts in the fight, for whoever comes in late: told by the host, and taken once the units are as his are.
    Bytes (*pack)() = nullptr;
    void (*take)(Reader& reader) = nullptr;
};

/** The next battle that begins here is this one. */
void PrepareModeBattle(const ModeBattle& battle);
/** It won't come, or is over. */
void DropModeBattle();
/** The battle that is on is a mode's, and shared or still waiting for the others. */
bool IsModeBattle();
/** It was one, and the others are gone: this game fights on alone. */
bool IsModeBattleAbandoned();
/** Who plays the enemies of the shared battle that is on; -1: they do it themselves. */
int GetEnemiesSeat();
/** What he chose for the enemy that acts now: `move` as dungeon_master packs it. */
void TellEnemyChoice(const Bytes& move);
enum EnemyChoice { ENEMY_WAIT, ENEMY_CHOSEN, ENEMY_NONE };  // not yet; it has come; it won't
/** The same in the others' games, asked each frame. */
EnemyChoice TakeEnemyChoice(Bytes* move);
/** The host: a bit for each seat that fights along. */
u32 GetModeBattleSeats();

}  // namespace online
}  // namespace pce
