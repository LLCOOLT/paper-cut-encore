#pragma once
// A character in one pose as a flat picture, put together from the pictures of its parts.

#include <map>
#include <string>
#include <vector>

#include "../wardrobe/png.h"
#include "types.h"

namespace gfx {
namespace models {
class DefaultObj;
}
}  // namespace gfx

namespace pce {
namespace play_as_anims {

/** The parts of a character in a pose: which picture, where, from the one farthest away to the nearest. */
struct Figure {
    struct Piece {
        std::string texture;
        f32 depth;
        // The place of the picture's left upper corner, and of its right and lower edge from there.
        f32 x, y, rightX, rightY, downX, downY;
    };
    std::vector<Piece> pieces;
};

/** `obj`, whose file is `file`, at the end of `recipe`, or for null as its own animation `stand` begins. */
Figure MakeFigure(gfx::models::DefaultObj* obj, const char* file, const char* recipe, const char* stand);

/** Draws it, `height` pixels high and cut to its size. `textures`: by name. Any thread may do it. */
png::Picture DrawFigure(const Figure& figure, const std::map<std::string, png::Picture>& textures, s32 height);

}  // namespace play_as_anims
}  // namespace pce
