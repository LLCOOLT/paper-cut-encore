#pragma once
// What the host asks the player in dialogs of the window (pce/gfx.h opens it).

#include <functional>
#include <string>

namespace pce {
namespace host {

/** Asks for a text of at most `maxLength` characters; `text` is what stands there first, and the answer. False: cancelled. */
bool AskText(const std::string& question, int maxLength, std::string* text);

/** Has the window that OpenWindow makes next begin in full screen. */
void StartFullScreen();

/** The file (UTF-8) that keeps where the window is, how large, and whether it is maximized. The next window opens there. */
void KeepWindowPlace(const std::string& path);

/** The screen the window opens on, as the player chose it in the launcher since the last window: 0 where it was, else its number. */
void StartOnScreen(int number);

/** Shows `message` with OK and Cancel; true for OK. */
bool Confirm(const std::string& message);

#if !defined(_WIN32) && defined(PCE_USE_SDL3)
/** Runs the SDL3 window and event loop on the main thread (required on macOS/iOS). */
void RunWindowHostLoop(const std::string& title, int width, int height, bool isFast, void (*gameEntry)());
#endif

/**
 * Closes the game's window, has `use` run on the window's thread, and opens the window again. gfx::LeaveWindow comes first. False:
 * there is no window any more. Without one, as in a test, `use` just runs.
 */
bool LendWindow(const std::function<void()>& use);

/** True while mobile OS reports the app is in the background (GPU submits paused). */
bool IsAppBackgrounded();
/** How many times the app has come back to the front. Android gives its window a new surface each time. */
int GetReturnCount();

/** Registers a callback run on WILL_ENTER_BACKGROUND to drain in-flight GPU work before suspend. */
void SetBackgroundDrainCallback(void (*fn)());

/**
 * What is kept before a phone stops the program: `ask` is called as it goes to the background, on the main thread, which
 * then waits for `isDone` for a second at most. The game's own thread still runs in that time; after it, it stops at its next picture.
 */
void SetBackgroundSave(void (*ask)(), bool (*isDone)());

/**
 * An iPhone's game goes on while a Control Centre or a call's banner lies over it, as others play with it and would lose it;
 * only the background holds it then. Otherwise it stands still behind them.
 */
void SetKeepsRunning(bool keepsRunning);

/** Nobody can see the window (a Mac's, in the Dock, hidden or covered): the system may let a picture for it wait for a second. */
bool IsWindowUnseen();

/** Called for each file or folder that is dropped on the game's window, on the window's thread; the path is UTF-8. */
void SetDropCallback(void (*fn)(const char* path));

}  // namespace host
}  // namespace pce
