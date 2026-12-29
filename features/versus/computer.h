#pragma once
// The computer on Luigi's side of a versus fight: his commands, his guards and how well he does his action commands.
// After Paper Cut's own (port/src/aurora/versus_cpu_aurora.c), whose numbers these are.

#include "types.h"

namespace hid {
class BasePad;
}  // namespace hid
namespace wld {
namespace btl {
class CommandWork;
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace pce {
namespace versus {

/** `skill`: PORT_VERSUS_EASY to PORT_VERSUS_HARD. */
void ResetComputer(int skill);
/** A command of the computer's is being chosen: once a frame. True: it has chosen, and the menus are put away. */
bool ChooseCommand(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit);
/** An attack lands on one of its side: ac::DFACRESULT_SUCCESS for a guard, _COUNTER for a superguard, else 0. */
s32 DrawGuard();
/** The action command of what it chose last goes right. */
bool IsCommandGood();
/** The computer's own controller, on which its action commands are played: Mario's player needs the first for guards. */
const hid::BasePad& GetComputerPad();

/** Settles on the operation (seq::ACT_OPERATION_*) as if it had been picked in the menus. */
void Decide(wld::btl::CommandWork* command, s32 operation);

}  // namespace versus
}  // namespace pce
