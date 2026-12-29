#pragma once
// Paper Cut's settings in this game: where their values stay, and which of them are options that this game has already.

namespace pce {
namespace paper_cut {

/**
 * Reads the player's values. The first frame does it; whoever runs Paper Cut's code before that calls it first. A second
 * call does nothing.
 */
void LoadSettings();

/** Makes the settings that are options of this game (settings_links.h) and those options the same again, both ways. */
void SyncOptions();

/** True: this key's value is an option of this game, and only settings.txt holds it. */
bool IsLinked(const char* key);

}  // namespace paper_cut
}  // namespace pce
