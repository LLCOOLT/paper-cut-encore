#pragma once
// Paper Cut's results screen over the game (runs_results.cpp).

namespace pce {
namespace paper_cut {

/** One frame of it. True: portResultsDraw has something to draw with the kit. */
bool RunResults();
/** Whether it is up and has the controls. */
bool HasResultsUp();

}  // namespace paper_cut
}  // namespace pce
