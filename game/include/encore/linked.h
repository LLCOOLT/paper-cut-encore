#pragma once
// The characters of the player's other games (features/paper_cut/linked_*.cpp).

#include "types.h"

/** The world has moved in this frame and isn't drawn yet. */
void pce_UpdateLinked();

namespace snd {
class Voice;
}
/** A sound was made and begins now: one of the linked ROM's may play in its place. On any thread. */
void pce_SoundBegins(snd::Voice* voice);

/** One frame of the partners' wheel, which points at this partner. */
void pce_WheelFriend(s32 party);

namespace gfx {
class SceneObj;
}
namespace ui {
class Layer;
class SceneNode;
}  // namespace ui
/** The partners' wheel shows the partner's face on `part`: a friend in her place has his own. */
void pce_PutWheelFace(ui::Layer& layer, const char* part, s32 place);
/** The Start menu makes the figures of its Party tab, or lets them go. */
void pce_OpenMenuFriends(ui::Layer& menu, ui::SceneNode* root, gfx::SceneObj* scene);
void pce_CloseMenuFriends();
/** The layer is one of those, and takes the file of the friends' paper. */
bool pce_IsMenuFriend(const ui::Layer* layer);

/** `label`, or the label of the text about the friend who stands in the place of the partner that it is about. */
const char* pce_GetFriendLabel(const char* label);

/** A fighter enters the battle. The first one has the battle's enemies of other games chosen. */
void pce_LinkedUnitEnters();
