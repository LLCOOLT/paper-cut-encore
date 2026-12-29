#pragma once
// The codes players share: "PREFIX1:" and a line of text in letters that survive a chat. The GameCube version makes and
// reads the same ones. Also the clipboard they are passed on by.

#include <string>
#include <utility>
#include <vector>

namespace pce {
namespace tools {

/** `prefix` and `body` as a code. */
std::string MakeCode(const char* prefix, const std::string& body);
/** Finds a code with this prefix in `text`, also with blanks and line ends in it. False: there is none. */
bool ReadCode(const char* prefix, const std::string& text, std::string* body);

typedef std::vector<std::pair<std::string, std::string>> CodeValues;
/** The parts of "KEY=VALUE;KEY=VALUE...". False when a part has no "=". */
bool ReadValues(const std::string& text, CodeValues* values);
/** A text as a value: ";", "=" and "%" would end it. */
std::string EscapeValue(const std::string& text);
/** The way back. What the game would read as a tag is left out: a shared code must not do more than say something. */
std::string UnescapeValue(const std::string& text);

/** The clipboard's text; empty when it has none. */
std::string PasteText();
bool CopyText(const std::string& text);

/** Asks for a whole number; false when it was cancelled or is none. It is brought within the limits. */
bool AskNumber(const char* label, int minimum, int maximum, int* number);

}  // namespace tools
}  // namespace pce
