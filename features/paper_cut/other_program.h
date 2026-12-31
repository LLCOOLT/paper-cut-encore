#pragma once
// Paper Cut itself, the program for the GameCube version: whether it is on this device, and its start.

namespace pce {
namespace paper_cut {

/** Whether it was found here. Asked again every few seconds, so it can be called for each picture. Main thread. */
bool HasPaperCut();
/** Starts it beside this program. False: it couldn't. */
bool OpenPaperCut();
/** The links papercut:// are Paper Cut's. Encore 0.1.0 took them where nobody had them: given back when they still open this program. */
void ReturnPaperCutLinks();

}  // namespace paper_cut
}  // namespace pce
