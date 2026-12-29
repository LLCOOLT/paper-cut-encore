#pragma once
// What the player types into the host's window, for the pages that have a line to type in. The window's thread tells of it,
// and the game takes it once a frame.

#include <string>

namespace pce {
namespace input {

/** For the host: letters as UTF-8. Of the control characters only '\b', a letter rubbed out, and '\n', Enter, from a phone's keyboard. */
void TypeText(const char* text);
/** For the game: everything since the last call. */
std::string TakeTypedText();

/** For the game, each frame: whether a line on the page is being typed in, and where it is, from the picture's top (0) to its
 * bottom (1). Phones show their keyboard then, and keep the line above it. */
void WantTyping(bool isWanted, float top = 0.0f, float height = 0.0f);
/** For the host. */
bool IsTypingWanted(float* top, float* height);

}  // namespace input
}  // namespace pce
