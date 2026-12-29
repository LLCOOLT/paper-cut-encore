#pragma once
// Finds the dark line that is drawn round each piece of a character.

#include <vector>

#include "types.h"

namespace pce {
namespace outline {

struct Picture {
    s32 width, height;
    std::vector<u8> pixels;  // red, green, blue, alpha
};

/** What of a pixel is line. */
struct Line {
    u8 weight;      // 0: no line, 255: all of it; between: the soft edge of the line towards the inside
    u8 colour[3];   // the line's own colour there
    s32 inside;     // the nearest pixel that is no line, -1 if there is none
};

/**
 * The line begins at the edge of the piece, is no brighter than `brightest` (the brightest of red, green and blue) and no
 * wider than `widest` pixels: what is wider is a dark part, such as a moustache.
 */
std::vector<Line> Find(const Picture& picture, s32 brightest, s32 widest);

}  // namespace outline
}  // namespace pce
