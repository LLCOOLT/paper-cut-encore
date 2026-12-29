#pragma once
// What the battle tells and asks online play (features/online/battle.cpp), so that the players of a room fight together.
// Outside of such a battle each changes nothing.

#include <random>

#include "types.h"

namespace as {
class Context;
}  // namespace as
namespace wld {
namespace btl {
class ACWork;
class CommandWork;
struct BtlPad;
struct FieldBattleInfo;
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** Mario has been touched, the curtain is down and the enemy's stage not made yet. True: not yet, as another player was touched in the
 * same moment, and his battle is to be this one; asked again. */
bool pce_SharedBattleMeets();
/** The battle is about to make its units. */
void pce_SharedBattleBegins(wld::btl::FieldBattleInfo* info);
/** Before the curtain, and before each act of `unit`. True: not yet, as another game is not there; asked again. */
bool pce_SharedBattleWaits();
bool pce_SharedActWaits(wld::btl::unit::BTLUNIT* unit);

/** While a command is chosen, once a frame. True: another player chooses it, and has not yet. */
bool pce_SharedCommandWaits(wld::btl::CommandWork* command);
/** Whether the command menu that is open only copies another player's. */
bool pce_IsCopiedMenu();
/** The command is settled: true if that was only the copy of another player's menu, which is put away again. */
bool pce_DropCopiedCommand(wld::btl::CommandWork* command);
/** The command is settled. */
void pce_TellSharedCommand(wld::btl::CommandWork* command);

/** The battle has read the player's controller: another's takes its place while his character acts. */
void pce_SharedPad(wld::btl::BtlPad* pad);

enum pce_SharedAnswer {
    PCE_SHARED_OWN,    // this game judges, as ever
    PCE_SHARED_WAIT,   // another does, and hasn't yet
    PCE_SHARED_TAKEN,  // another did, and its result is set
};
/** The result of an action command, asked for by a script until it is there; and what this game makes of it. */
pce_SharedAnswer pce_TakeSharedAction(wld::btl::ACWork* ac);
void pce_TellSharedAction(const wld::btl::ACWork* ac);
/** The guard of `unit`: waits for the other game a moment, as the attack lands now. False: this game judges. */
bool pce_TakeSharedGuard(const wld::btl::unit::BTLUNIT* unit, s32* result);
void pce_TellSharedGuard(const wld::btl::unit::BTLUNIT* unit, s32 result);
/** A Stylish move, before each of its frames. True: another player's, whose press isn't known yet. */
bool pce_SharedStylishWaits(wld::btl::ACWork* ac);
/** This player's is decided. */
void pce_TellSharedStylish(const wld::btl::ACWork* ac);

/** Whether the audience keeps its presents, which would fall differently in each game. */
bool pce_KeepsPresents();

/**
 * While it lives, random numbers come from a row that is the same in every game of the battle. Each kind of code has its
 * own row, begun anew with each act, so that what one game draws more often than another (the audience) does no harm.
 */
class pce_SharedChance {
public:
    enum Row { SEQUENCE, ACTION, ATTACK, ROW_COUNT };
    explicit pce_SharedChance(Row row);
    /** For a script: only that of the unit whose act it is. */
    explicit pce_SharedChance(const as::Context* context);
    ~pce_SharedChance();
    pce_SharedChance(const pce_SharedChance&) = delete;
    pce_SharedChance& operator=(const pce_SharedChance&) = delete;

private:
    void begin(Row row);
    std::mt19937* m_Row = nullptr;
};
