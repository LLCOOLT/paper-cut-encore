#pragma once
// RecompLauncher, which can install the program, start it and keep it up to date (docs/RELEASING.md).

namespace pce {

/** The launcher started the program (RECOMPLAUNCHER=1). It brings the updates then, so the program looks for none itself. */
bool IsStartedByLauncher();

/** Requests returning from the game back to the launcher window. */
void RequestBackToLauncher();
/** True once if the player asked to return to the launcher. */
bool TakeBackToLauncherRequest();

/** Whether the program's own launcher can come over the running game: on phones, whose apps can't start themselves again. */
bool HasLauncherHere();

enum LauncherAnswer {
    LAUNCHER_SAME_GAME,   // the player plays on
    LAUNCHER_OTHER_GAME,  // another copy was chosen, which counts from the next start: this program has read its files from the first
    LAUNCHER_LEFT,        // the player or the system has closed it
};
/**
 * Shows it and comes back with what the player did. For the game's own thread between two pictures, where nothing of the game may
 * be under way: that thread stands still for as long, the sound is held, and the window is given to the launcher.
 */
LauncherAnswer ShowLauncherHere();

}  // namespace pce
