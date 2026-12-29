#pragma once
// The letters of the menus' language where the game's text is in another one (other_letters.cpp).

namespace font {
class FontFile;
}

namespace pce {
namespace paper_cut {

/** The game's own outlines for the menus' language, once they are read; null: the language needs none but those of file 1. */
const font::FontFile* GetOtherOutlines();

/** A Cyrillic letter: the game's outlines have each in the room of a Japanese one, far too wide for a word. */
bool IsSpreadLetter(unsigned int code);

/** Has portGameFontHas (text.cpp) ask the fonts again. */
void ForgetKnownLetters();

}  // namespace paper_cut
}  // namespace pce
