#pragma once
// Paper Cut's mixer in this game: its volumes for the game's own sounds, and its own sounds on top of them.

#include "types.h"

namespace pce {
namespace paper_cut {

enum Category { CATEGORY_MUSIC, CATEGORY_SFX, CATEGORY_AMBIENCE, CATEGORY_COUNT };  // as port/audio_mix.h counts them

/** How loud a category is, 0 to 1: its slider and its switch, and for the music how far it dips. Any thread. */
f32 GetCategoryGain(Category category);

/** One frame: reads the player's volumes and lets the music dip. */
void UpdateMixer();

}  // namespace paper_cut
}  // namespace pce

/** The master volume with its switches (Paper Cut's name for it), 0 to 1. */
extern "C" float salPcOutputGain(void);
