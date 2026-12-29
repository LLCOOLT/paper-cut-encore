#pragma once
// The GameCube game's music by its names (linked_music.cpp): Paper Cut's lists of which of a linked game's songs plays where
// are made for them, and this game's streams have other names.
#include <string>
#include <vector>

namespace linked {

/** The player's own file for a stream of Super Paper Mario, by the stream's path on its disc; empty: there is none. */
std::string FindYoursForSpm(const std::string& path);

/** The tracks' names, each once. The first is "", for none. */
const std::vector<const char*>& GetTrackNames();

/** The track that a stream of this game ("BGM_FLD_Plain_S1") is in the map `map`; null for one the GameCube game hasn't. */
const char* GetTrackOf(const std::string& stream, const char* map);

/** Starts the music of the place again, if it can be heard, so a soundtrack chosen now plays now. */
void RestartMusic();

}  // namespace linked
