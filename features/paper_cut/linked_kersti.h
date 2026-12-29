#pragma once
// Who floats beside Mario on the field: Kersti, and the Pixl that follows him (linked_kersti.cpp).

namespace linked {

/** Kersti is with Mario, who can walk. */
bool IsKerstiHere();
/** This place on the picture (hud.h's 1920 by 1080) is on her, for a click or a tap. */
bool IsOnKersti(float x, float y);
/** She asks what Mario wants to know, and tells it. */
void AskKersti();

}  // namespace linked
