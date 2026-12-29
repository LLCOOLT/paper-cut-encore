#pragma once
// Who stands beside the rows of the Wardrobe page: the character that is being dressed, big, in the colours, the skin, the
// costume and the gold chosen now.

#include <string>

namespace wld {
namespace base {
class Model;
}  // namespace base
namespace chr {
class ModelCtrl;
}  // namespace chr
}  // namespace wld

namespace pce {
namespace wardrobe {

enum { STAGE_NOBODY = -1, STAGE_PLAYER = 0, STAGE_PEACH = 8 };  // between them a partner by number (pouch::PARTY_*)

/** To be said in each frame in which somebody stands there. `x`: the middle, `y`: the feet, on a screen of 1920 by 1080; `depth`: before what. */
void ShowOnStage(int who, float x, float y, float size, float depth);

/** The name of the file of the character who stands there; empty: nobody does. */
const std::string& GetFileOnStage();

/** The player's character while it stands there, or null. */
wld::base::Model* GetPlayerOnStage();
/** Whoever stands there, as the game's functions for characters take him, and which one it is; null: nobody. */
wld::chr::ModelCtrl* GetControlOnStage(int* who);

}  // namespace wardrobe
}  // namespace pce
