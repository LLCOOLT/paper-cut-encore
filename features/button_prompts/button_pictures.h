#pragma once
// What stands for the characters of the game's font of button pictures, by "Button prompts" and player 1's controller.
#include <string>
#include <vector>

#include "button_glyphs.h"
#include "types.h"

namespace pce {
namespace button_prompts {

struct Look {
    u32 code = 0;      // another character of the font; 0: a picture of ours, by the rest
    std::string name;  // what such a picture is known by: another look, another name
    std::string label;
    GlyphSpec spec;
};

/** False: `code` has the game's own picture, or is no button. */
bool FindLook(u32 code, Look* look);

/** The picture of a look without a character, as high as asked: how much of each pixel the button covers, its letter left out. */
std::vector<u8> DrawLook(const Look& look, int height, int* width);

}  // namespace button_prompts
}  // namespace pce
