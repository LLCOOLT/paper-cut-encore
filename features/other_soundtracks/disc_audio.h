#pragma once
// Original GameCube/Wii disc audio reader and catalog (X31):
// supports .brstm (via pcc::audio::OpenBrstm), .dsp (Nintendo DSP-ADPCM), and .stm (GC ADPCM streams).
// Strictly reads user-supplied extracted files only; no copyrighted audio bundled, no decryption.

#include <memory>
#include <string>
#include <vector>

#include "pce/music.h"

namespace pce {
namespace other_soundtracks {

struct DiscTrackEntry {
    std::string stemLower;  // filename without extension, lowercase
    std::string displayName;
    std::string path;       // UTF-8 full path on disk
    std::string format;     // "BRSTM", "DSP", or "STM"
    int sampleRate = 0;
    int channels = 0;
    bool loops = false;
};

/** Opens a .dsp, .brstm, or .stm file as a 48 kHz stereo float MusicFile; nullptr if unreadable or unsupported. */
std::unique_ptr<audio::MusicFile> OpenDiscMusicFile(const std::string& path);

/** Returns true if the path extension is .dsp, .brstm, or .stm (case-insensitive). */
bool IsDiscAudioPath(const std::string& path);

/** Configures and rescans the user's extracted GameCube stream folder. Returns cataloged track count. */
int SetDiscFolder(const std::string& folder);
int RescanDiscFolder();
std::string GetDiscFolder();
int GetDiscTrackCount();
std::vector<DiscTrackEntry> GetDiscCatalog();
bool FindDiscTrack(const std::string& stemLower, audio::MusicReplacement* out);

}  // namespace other_soundtracks
}  // namespace pce
