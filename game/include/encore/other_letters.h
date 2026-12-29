#pragma once
// The letters of the menus' language on the game's buttons and titles (features/paper_cut/other_letters.cpp).

#include "types.h"

#include "nn/font/font_Font.h"

/** What draws the letters of font file `file`, whose own font is `own`: that one, or one that lends it the letters it hasn't. */
const nn::font::Font* pce_LendLetters(u32 file, const nn::font::Font* own);
