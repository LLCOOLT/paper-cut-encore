#pragma once
// What features have the system's voice say.

#include <string>

#include "types.h"

namespace speech {

/** Whether the message windows are read aloud. */
bool IsReading();

/** Says the text now, also when nothing is read aloud otherwise: the player asked for it. In the game's language. */
void Say(const std::u16string& text);
/** What stands over the rows of a list: read before the row that the cursor is on. */
void SetQuestion(const std::u16string& text);

/** Says what is seen. The pages of a message that open meanwhile wait until it was said. */
void Describe(const std::u16string& text);

/** Whether the voice is still at it. */
bool IsSpeaking();

/** The game's text of a label for the voice: its numbers filled in, its lines and pages apart. (UTF-8) */
std::string GetSpoken(const char* label);

}  // namespace speech
