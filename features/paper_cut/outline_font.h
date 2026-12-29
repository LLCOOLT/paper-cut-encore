#pragma once
// A font of outlines that lies in the program, for the game's own texts.
#include "nn/font/font_Font.h"

namespace pce {
namespace paper_cut {

/** The font, as wide as `own` in a line of text, so that its lines still fit. It stays for good. Null when it can't be made. */
nn::font::Font* MakeOutlineFont(const unsigned char* data, unsigned int size, const nn::font::Font& own);

}  // namespace paper_cut
}  // namespace pce
