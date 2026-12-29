#pragma once
// The GameCube game's rules of the field in the place of this game's (features/paper_cut/original_field.cpp), each while its
// switch is on (original_rules.h).

#include "encore/original_rules.h"
#include "types.h"

namespace wld {
namespace chr {
class Chr;
}
namespace fld {
namespace npc {
class Npc;
}
namespace player {
class Player;
}
}  // namespace fld
}  // namespace wld

/** Whether an enemy sees `target`, and whether it has lost him: from its left or right side, through walls, and near it all round. */
bool pce_SeesLikeOriginal(const wld::fld::npc::Npc* npc, const wld::chr::Chr* target);
bool pce_LosesLikeOriginal(const wld::fld::npc::Npc* npc, const wld::chr::Chr* target);
/** Whether Mario on a pipe goes down it now: the stick held down. */
bool pce_TakesPipe(const wld::fld::player::Player* player);
/** How many frames Yoshi flutters, of the `frames` this game gives him. */
f32 pce_GetFlutterTime(f32 frames);
/** How far beyond its body an enemy of this kind is struck by the hammer less than here, on each side. */
f32 pce_GetLostStrikeReach(const char* kind);
