#pragma once
// External game soundtrack mapper and Per-Place Music selector.
// Safely integrates with pce::audio::OpenMusicFile / SetMusicFinder only when enabled.

#include <memory>
#include <string>

#include "pce/music.h"

namespace pce {
namespace other_soundtracks {

enum SoundtrackSource {
    SOURCE_OFF = 0,
    SOURCE_COLOR_SPLASH = 1,
    SOURCE_ORIGAMI_KING = 2,
    SOURCE_STICKER_STAR = 3,
};

/** Opens .dsp/.brstm/.stm via disc_audio, else delegates to pce::audio::OpenHostMusicFile. */
std::unique_ptr<audio::MusicFile> OpenExternalOrHostMusicFile(const std::string& path);

/** Resolves a game stream path through Per-Place Music -> External Soundtrack -> GC Disc catalog. */
bool ResolveStream(const std::string& stream, audio::MusicReplacement* replacement);

int RescanExternalSoundtracks();
int GetExternalTrackCount();
int GetPlaceOverrideCount();
void SetSoundtrackFolder(int source, const std::string& folder);
std::string GetSoundtrackFolder(int source);
int CountSoundtrackTracks(int source);
void OpenPlacesMusicPage();
void StartPickGcDiscFolder();

}  // namespace other_soundtracks
}  // namespace pce
