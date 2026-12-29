// "TTYD look" of the Paper Mario 64 partners: the paper model that the GameCube disc has of each, with the motions a partner needs added
// by Paper Cut's recipes (its pm64_models_pc.c).
#pragma once

#include "linked_sprite.h"

namespace linked {

class Figure;

/** `partner`: 1 Goombario .. 8 Bow. Null while the setting is off, without the linked disc, and until it has been read. */
Figure* GetPaperLook(int partner);
// This game's rooms and people are a fifth of the GameCube game's lengths; a View's size counts from Mario's height in linked_figure.cpp.
const float PAPER_SIZE = 0.2f * 21.8f / 4.0f;

/** Patty, one of Luigi's partners, whom only the disc has. Null without it and until he has been read. */
Figure* GetPatty();
/** The motion that his move asked for by name (luigiHostPose), or null. */
const char* GetPattyPose();
/** His animation for what he does. */
int FindPaperAnim(Figure* figure, Doing doing);

}  // namespace linked
