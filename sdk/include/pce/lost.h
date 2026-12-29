#pragma once
// The graphics gone while the program runs: the card was reset, switched off or got a new driver, or the driver never comes back.

namespace pce {
namespace gfx {

/**
 * `listener` is called once when a call of the driver says that the card is gone, on the thread that made the call; nothing can be
 * drawn any more. When it returns, the program ends as after a crash.
 */
void SetLostListener(void (*listener)(const char* what));

/** Of the driver's calls that run now the one that began first, as a number of its own; 0: none runs. Any thread. */
unsigned long long GetLongestDriverCall();

}  // namespace gfx
}  // namespace pce
