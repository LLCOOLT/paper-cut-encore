#pragma once
// Turns a recipe (recipes.h) into an animation of this game's for a character's model (rigs.h), and plays it there.

#include "rigs.h"
#include "types.h"

namespace gfx {
struct ModelAnimSet;
namespace anim {
class Anim;
}
namespace models {
class DefaultObj;
}
}  // namespace gfx

namespace pce {
namespace play_as_anims {

/** What to play. */
struct Order {
    const char* file;    // the character's: "LUG", "PCH_Back" ..
    const char* recipe;
    bool isBackRecipe;   // one that was made for his back
    const char* stand;   // the animation of his own whose first frame is the pose at rest
    const char* name;    // what the animation will be called
    f32 drop;            // so much lower, for a model whose origin is not at its feet
    f32 scale;           // the size he is shown in: what comes from Mario is divided by it
    Choice::How how;
    Choice::Carry carry;
    const gfx::anim::Anim* own;  // Mario's animation, if he is carried: the result is as long as that
};

/** Plays it on channel 0 of `obj`. Null: it doesn't work for this model. */
gfx::anim::Anim* Play(gfx::models::DefaultObj* obj, const Order& order);

/** The hammer that goes with it, on `hammer`, a model of Mario's of which only that is shown. False: the recipe has none. */
bool PlayHammer(gfx::models::DefaultObj* hammer, gfx::models::DefaultObj* obj, const Order& order, const char* name);

/** Peach's closed parasol on `hammer` as the hammer is while it flies; `rank`: 0 to 2, below 0: nothing is seen. */
bool PlayThrownParasol(gfx::models::DefaultObj* hammer, s32 rank);

}  // namespace play_as_anims
}  // namespace pce
