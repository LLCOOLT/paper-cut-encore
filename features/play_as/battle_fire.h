#pragma once
// Bowser with Mario's hammer moves in battle: he breathes fire, spits it, or comes down on the ground.

#include "types.h"

namespace gfx {
namespace models {
class DefaultObj;
}
}  // namespace gfx

namespace pce {
namespace hero_moves {

/** The flame of his own stages. It blows to the left. */
inline constexpr char FLAME[] = "Eff_chKPA_FLD_Breath_Fire";

/** What he does for one of Mario's animations. */
struct Act {
    const char* pose = nullptr;  // his own animation, without "N_"; null: nothing special
    f32 share = -1.0f;           // how far it is, 0 to 1; below 0: it runs
    u8 hop = 0;                  // as in pce_Look
};
/**
 * `clip`: Mario's animation, without "N_", which is at `frame` of `length`; `spin`: his pose's name while he whirls with the
 * hammer, else null. Every frame that it shows: the flame hangs on it.
 */
Act GetBattleAct(const char* clip, f32 frame, f32 length, const char* spin);

/**
 * How much further back than Mario he is drawn, for pce_Look::reserved: the flame needs room before the one it strikes, where
 * Mario's hammer walks right up. Only the picture moves; it comes on over the way there and goes off over the way back.
 */
u8 GetStandBack();

/** The thrown hammer, `hammer`, is a ball of fire in this frame. */
void ShowFireball(const ::gfx::models::DefaultObj& hammer);

}  // namespace hero_moves
}  // namespace pce
