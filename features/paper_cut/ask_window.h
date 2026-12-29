#pragma once
// A small window of the host's own on Linux and Mac that asks for a text or for yes or no: with the keyboard, the mouse, a
// finger or a controller, which has letters to choose from there.

#include <string>

struct SDL_Window;

namespace pce {
namespace host {

/**
 * Shows `question` over `parent` (may be null) until it is answered; the thread that has the windows calls it. With `text` a line
 * to type in, with at most `maxLength` characters; its letters are the start. False: cancelled.
 */
bool ShowAskWindow(SDL_Window* parent, const std::string& question, int maxLength, std::string* text);

}  // namespace host
}  // namespace pce
