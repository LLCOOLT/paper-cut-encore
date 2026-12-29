#pragma once
// The game's music, shuffled or replaced by the player's files. The files are in the folder "music" next to the settings.
// Paper Cut's settings choose (Audio > Soundtrack).

#include <string>

namespace pce {
namespace audio {
struct MusicReplacement;
}  // namespace audio

namespace soundtrack {

bool IsShuffled();
/** The same number below `count` for the same music in the same room as long as the game runs. */
int Shuffle(const std::string& music, int count);
/**
 * With the player's files in the shuffle: whether one of the folder "battle" has its turn among `own` themes of the game's. It then
 * plays in the place of the battle's own `music`.
 */
bool ChooseBattleFile(const char* music, int own);

/**
 * Another source of music, asked before the player's files: `stream` is the game's file, and true means that `replacement`
 * plays instead. For the start of the program; `find` is called from any thread and must not wait.
 */
void AddSource(bool (*find)(const std::string& stream, audio::MusicReplacement* replacement));
/** After a source's choice changed: the room's music begins again, from where it comes now. */
void PlayFromNow();

/**
 * The player's file for a song of a linked game, by the name of the song: PM64_JR_TROOPA_BATTLE, SPM_FRACKTAIL_BATTLE. Such files play
 * only in the place of their song. Empty: there is none, or the player's music is off. Any thread.
 */
std::string FindLinked(const std::string& name);

/** Reads the folder again; how many files are in it. */
int Rescan();
/** The name of the player's file that plays now, or empty. */
std::string GetPlaying();

/** One frame. */
void Update();

}  // namespace soundtrack
}  // namespace pce

/** What the voice `name` plays instead of `music`; `music` itself when nothing shall change. */
const char* pce_GetMusic(const char* name, const char* music);
