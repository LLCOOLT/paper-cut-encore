#pragma once
#include <stdint.h>

#include <vector>
// The face of a friend from a linked game on one of the game's icons.

namespace gfx {
namespace models {
class DefaultObj;
}  // namespace models
}  // namespace gfx

namespace linked {
class Figure;

const int FACE_SIZE = 128;
/** The face itself, FACE_SIZE pixels high and wide, rows from the top. False as below. */
bool ReadFace(int member, std::vector<uint8_t>* rgba);

/** Puts it on the material "Mt_Icon". False: he has no face, or it can't be read. */
bool PutFaceOnIcon(gfx::models::DefaultObj* icon, int member);
/** The same for a sprite of Paper Mario 64's as it stands in its row `row`. `palette` -1: its own colours. */
bool PutSpriteOnIcon(gfx::models::DefaultObj* icon, int sprite, int palette, int row);
/** The same for a model of Super Paper Mario or Sticker Star as this animation begins; false, too, while it is still being read. */
bool PutFigureOnIcon(gfx::models::DefaultObj* icon, Figure& figure, int anim);

}  // namespace linked
