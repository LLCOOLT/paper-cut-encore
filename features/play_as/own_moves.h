#pragma once
// Moves that a feature gives to one fighter, as tables. The list, the choice of a target and the price are the game's, since
// each move is a weapon in its lists. The action commands are the game's too (wld/btl/ac.h). The attack itself is no script:
// own_moves.cpp moves the fighter frame by frame and hits with the game's BattleCheckDamage, so that defence, badges,
// counters and statuses count as for any other hit.

#include "types.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"

namespace pce {
namespace own_moves {

using wld::btl::data::WEAPON;
using wld::btl::unit::BTLUNIT;

/** HOLD: the stick to the left until the star. TIMED: A as he hits. MASH: A again and again.
 *  SURE: none, it always goes well. */
enum Command { HOLD, TIMED, MASH, SURE };
/** LOW: one enemy, not on the ceiling. ANY: one enemy anywhere. GROUND: all that stand. ALL: all. HERO: Mario.
 *  FRIEND: one of Mario's side, the one who makes the move too. */
enum Reach { REACH_LOW, REACH_ANY, REACH_GROUND, REACH_ALL, REACH_HERO, REACH_FRIEND };
/** RAM: runs into the target. LEAP: jumps on it. DROP: falls on it from above. SLIDE: through all of them.
 *  NEAR: goes up to the first and stays before it. STAND: stays where he is. */
enum Way { WAY_RAM, WAY_LEAP, WAY_DROP, WAY_SLIDE, WAY_NEAR, WAY_STAND };

struct Move {
    const char* name;   // labels of texts
    const char* about;
    const char* help;   // for its command
    const char* row;    // the game's move in whose row of the party menu it stands, and whose icon it has
    s32 rank;           // the partner's rank that it needs
    s32 fp;
    Command command;
    Reach reach;
    Way way;
    s32 power[3][2];    // by rank; after a bad and a good command. All 0: it does no damage
    s32 hits[3];        // the most hits, by rank; each good press brings the next one
    u32 element;        // WEAPON_ELEMENT_*
    u32 special;        // WEAPON_SPECIAL_FLAG_*, beside those of every attack
    u32 resist;         // WEAPON_COUNTER_RESIST_*
    const char* effect; // on each target, or null
    /** Last changes to the weapon before the hits, or null. `level`: how good the command was, 0 (bad) to 3 (a full gauge). */
    void (*prepare)(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level);
    /** After the hits, or null. `dealt`: the HP that they took. */
    void (*finish)(BTLUNIT* unit, s32 rank, s32 level, s32 dealt);
    s32 stars = 0;             // the Star Power it costs, whole ones
    s32 lead = 0, rest = 0;    // sixtieths of a second for a show of its own before the hits and after them
    const char* icon = nullptr;    // instead of the one of `row`
    s32 stylish = 0;               // for so many sixtieths after the hits, A is a Stylish move; 0: it has none
};

/** The moves of one fighter. A global object: it adds itself to the list. */
struct MoveSet {
    MoveSet(s32 kind, s32 party, bool (*isOn)(), const char* hitBase, const Move* moves, s32 count);

    s32 kind;             // ACTCLASS_*, the list they stand in
    s32 party;            // PARTY_*, whose own moves they replace; -1: they are added to Mario's
    bool (*isOn)();
    const char* hitBase;  // the game's weapon that the hits are made from and by whose name they are known
    const Move* moves;
    s32 count;
    WEAPON* weapons;      // of the lists; they keep their place, as the game holds pointers to them
    void (*look)(BTLUNIT* unit, const Move& move, s32 step) = nullptr;
    /** Puts its entries, from `first` to `end` (not in it) at the end of the list, where they belong; null: they stay there. */
    void (*sort)(wld::btl::CommandWork* command, s32 first, s32 end) = nullptr;
};

/** For MoveSet::look: the command begins, the attack begins, it hits, the Stylish move was good, it is over (also when it is cut short). */
enum Step { STEP_COMMAND, STEP_ATTACK, STEP_HIT, STEP_STYLISH, STEP_END };

/** One of these moves is going on. */
bool IsPlaying();

/** The Star Power that the move which plays now has cost; 0: none plays. */
s32 GetPlayedStars();

/** Whom the move that plays now was aimed at first, while it is on the stage; else null. */
BTLUNIT* GetAim();

/** Mario on the stage, while he has HP; else null. */
BTLUNIT* GetHero();

}  // namespace own_moves
}  // namespace pce
