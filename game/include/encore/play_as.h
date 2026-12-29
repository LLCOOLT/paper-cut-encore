#pragma once
// Another character is shown in the place of Mario or of a partner (features/play_as/looks.cpp says how).

#include <string.h>

#include "types.h"
#include "wld/base/model.h"

namespace wld {
namespace chr {
class ModelCtrl;
}  // namespace chr
namespace fld {
namespace data {
struct ModelSet;
}  // namespace data
}  // namespace fld
}  // namespace wld

/** What a model shows in place of its current render object. All 0: nothing else. */
struct pce_Look {
    u8 obj;    // the render object shown, or 0 for the model's own (0 is always an own one)
    u8 scale;  // its size in percent, 0 for 100
    u8 hop;    // how high it is above its place, in 1/100
    u8 reserved;  // the render object of what it holds, or 0; from PCE_LOOK_BACK on: how far to the left of its place it is
};
const u8 PCE_LOOK_BACK = 128;             // (no model has so many render objects)
const f32 PCE_LOOK_BACK_STEPS = 25.0f;    // so many to one length
const u8 PCE_LOOK_STRAIGHT = 255;         // as `hop`: at its height, but turned to the right whatever the model does
static_assert(sizeof(pce_Look) == sizeof(wld::base::Model::pad_fc), "the look must fit into the model's unused bytes");

inline pce_Look pce_GetLook(const wld::base::Model* model) {
    pce_Look look;
    memcpy(&look, model->pad_fc, sizeof(look));
    return look;
}
inline void pce_SetLook(wld::base::Model* model, const pce_Look& look) {
    memcpy(model->pad_fc, &look, sizeof(look));
}

/**
 * The files `set` of the player's, a partner's or a battle unit's model `id` are about to be loaded. Returns `set`, or a copy
 * that has the files of the one shown instead behind its own.
 */
const wld::fld::data::ModelSet* pce_AddLooks(const char* id, const wld::fld::data::ModelSet* set);

/**
 * The same for somebody in the story: who is played there as the hero is shown as Mario here, and Mario as the hero. Partners stay.
 */
const wld::fld::data::ModelSet* pce_AddDouble(const wld::fld::data::ModelSet* set);

/** One frame of a model that may have such files: shows the other one, in the pose that fits. `left`: it faces left. */
void pce_UpdateLook(wld::chr::ModelCtrl& loads, bool left);

/**
 * The file of character/pera that the pause menu shows instead of Mario's, or null. Who that is stays the same while the menu is
 * open: `isOpening` says that its models are being asked for.
 */
const char* pce_GetMenuPick(bool isOpening = false);
/** Whether he is golden there without the medal. */
bool pce_IsMenuGold();

/** How much of the world the sheets of the paper mode show, 1 as Mario needs it: more for a file with a bigger character on it. */
f32 pce_GetSheetSize(const char* file);

/** Where the render object of `look` stands, from the model's own matrix. */
nn::util::MatrixRowMajor4x3fType pce_PlaceLook(const pce_Look& look, const nn::util::MatrixRowMajor4x3fType& matrix);
