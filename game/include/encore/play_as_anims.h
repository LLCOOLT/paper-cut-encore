#pragma once
// The animations of the characters that Play as shows (features/play_as_anims): for each of Mario's the same motion.

namespace wld {
namespace base {
class Model;
}
namespace chr {
class ModelCtrl;
}
namespace fld {
namespace data {
struct ModelSet;
}
}  // namespace fld
}  // namespace wld

/**
 * The files `set` of the model `id` are about to be loaded. Returns `set`, or for the one played in Mario's place a copy with
 * Mario's own file once more, whose hammer goes into that one's hand. Comes before pce_AddLooks.
 */
const wld::fld::data::ModelSet* pce_AddHammer(const char* id, const wld::fld::data::ModelSet* set);

/** `loads`, a model that is shown, becomes one with the files `set`: those that it has not are loaded and put behind the others. */
void pce_ChangeFiles(wld::chr::ModelCtrl& loads, const wld::fld::data::ModelSet* set, const char* name);

/** One frame of a player's or battle unit's model. True: the one played shows and moves; false: leave it to pce_UpdateLook. */
bool pce_UpdateMotion(wld::chr::ModelCtrl& loads, bool left);

/** `model` is about to be deleted. */
void pce_ForgetLooks(const wld::base::Model* model);
