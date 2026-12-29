#pragma once
// Flip to 3D (linked_flip.cpp).

#include "types.h"

namespace linked {

/** Tippi (or Tiptron) may flip the room: the setting is on and nothing forbids it. */
bool CanFlip();
bool IsFlipped3D();
/** Into the room's depth, or back out of it. */
void ToggleFlip3D();
/** How far round Mario the camera is turned, in degrees, and how much of its distance it keeps. */
f32 GetFlipTurn();
/** The eye of the view and the point it looks at, each frame that it is turned. */
void SetFlipView(const f32* eye, const f32* at);
f32 GetFlipDistance();

/** What is hidden in the rooms so that only the flipped view shows it. */
int GetFlipSecretsCount();
int GetFlipSecretsFound();

}  // namespace linked
