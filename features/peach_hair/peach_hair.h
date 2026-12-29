#pragma once

namespace gfx {
namespace models {
class DefaultObj;
}
}  // namespace gfx

namespace pce {
namespace peach_hair {

/** Ties up the hair of a model of Peach that is about to be drawn, if the player wants it so. Any other model: nothing. */
void Dress(::gfx::models::DefaultObj& model);

}  // namespace peach_hair
}  // namespace pce
