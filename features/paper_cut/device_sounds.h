#pragma once
// Which sound plays in the place of another: Paper Cut's sound editor and its randomizer's shuffle (port/sound_shuffle.h).

namespace pce {
namespace paper_cut {

/** The name of the music or the sound effect that plays instead of `name`; `name` itself when nothing is changed. */
const char* RemapSound(const char* name);
/** The version of a track that the Sound Gallery plays, all its parts at once, or the track itself: alone it can be silent. */
const char* GetGalleryMusic(const char* track);

}  // namespace paper_cut
}  // namespace pce
