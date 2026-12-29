#pragma once
// The recipes as features/play_as/looks.cpp shows them: by the animation Mario plays out of sight, and by its clock.

#include <string>

#include "types.h"

namespace gfx {
namespace anim {
class Anim;
}
namespace models {
class DefaultObj;
}
}  // namespace gfx
namespace wld {
namespace base {
class Model;
}
}  // namespace wld

namespace pce {
namespace play_as_anims {

/** Who is shown, and what for. */
struct Showing {
    const char* front;                 // his file, without a back's name: "LUG", "PCH", "KPA"
    const char* clip;                  // Mario's animation, without "N_"
    bool isBack;                       // `obj` is his back
    bool isSpin;                       // it is one of MAR_HammerR's (SPIN in rigs.h)
    bool isBattle;
    f32 scale;                         // the size `obj` is shown in
    const char* stand;                 // the animation of his own that starts with his pose at rest
    gfx::models::DefaultObj* obj;
    gfx::models::DefaultObj* hammer;   // Mario's file once more, for the hammer in his hand; or null
    const gfx::anim::Anim* own;        // Mario's animation, whose clock counts
};

enum Shown {
    SHOWN_NOTHING,       // Mario's own picture has to show
    SHOWN_POSE,          // `pose` has the animation of his own that fits; it is not played yet
    SHOWN_RECIPE,        // the recipe is on `obj`
    SHOWN_WITH_HAMMER,   // and the hammer on `hammer`
};
Shown Show(const Showing& showing, std::string* pose);

/** The name of an animation without what the files put before it: "N_", "M_" or "R_". */
inline const char* GetClip(const char* name) { return name[0] != '\0' && name[1] == '_' ? name + 2 : name; }

/** For tests: as if Mario played the animation `clip`, standing still at `frame` (below 0: running). Null: no more. */
void SetTestClip(const char* clip, f32 frame);
/** The same for Mario as himself, to compare the others with him. */
void PlayTestClip(gfx::models::DefaultObj* mario);
/** For tests: writes what each animation of Mario's files in `model` becomes; returns how many have nothing. */
s32 CheckAll(wld::base::Model* model, const char* front, bool isBattle);

}  // namespace play_as_anims
}  // namespace pce
