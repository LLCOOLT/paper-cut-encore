#pragma once
// What the test player (game/src/encore/pilot_checks.cpp) puts in the place of the computer: keys of the keyboard and the
// clipboard. Nothing of it is on in a game that somebody plays.

#include <stdint.h>

#include <string>

namespace pce {
namespace testing {

/** From the first call of Begin on the test player holds the keyboard, and the window counts as being in front. */
void Begin();
bool IsOn();
/** Tries each way to another computer; the log says of each whether it was refused. */
void TryNetwork();
/** Holds a key (Windows' number) or lets it go. */
void HoldKey(int key, bool isHeld);
bool IsKeyHeld(int key);
/** An Xbox-style controller with this state (the bits of input::Button, the sticks up to 32767) in the place of a real one. */
void HoldPad(uint32_t buttons, int leftX, int leftY, int rightX, int rightY);
/** The controller of HoldPad goes away. */
void DropPad();
/** False: the test has none. `sticks`: left x and y, right x and y. */
bool GetPad(uint32_t* buttons, int (*sticks)[4]);
/** What the controller was told to do last: how hard it shook at most since the last call. */
void NoteShake(float low, float high);
void TakeShake(float* low, float* high);
/** What the controllers of players 2 to 4, a bit for each number, are told to do: in a test, a line in the log for each change. */
void NoteTakenShakes(uint32_t pads, float low, float high);
/** The clipboard of the test, so that the tester's own stays as it is; null when no test is on. */
std::string* GetClipboard();
/**
 * A test shows none of the system's windows for choosing a file or folder: they would be on the tester's own screen. True
 * in a test, and `path` is then the answer: what ChooseInDialog gave, once, or nothing, as if the window had been closed.
 */
bool AnswerDialog(std::string* path);
/** The path that the next window for a file or folder answers. */
void ChooseInDialog(const std::string& path);
/** In a test, a line in the log with a text that is on the screen: "[seen] WHERE: TEXT". Nothing else. */
void Say(const char* where, const std::u16string& text);

}  // namespace testing
}  // namespace pce
