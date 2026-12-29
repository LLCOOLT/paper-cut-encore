#pragma once
// The player's own music files, by Paper Cut's reader.

#include <stdint.h>

#include <memory>
#include <string>

#include "pce/music.h"

namespace pce {
namespace paper_cut {

/** Any thread. Null: it can't be read. */
std::unique_ptr<audio::MusicFile> OpenMusicFile(const std::string& path);

/** The file's loop in the mixer's frames, from the loop finder, the file's tags or a .loop file beside it. False: none. */
bool GetMusicLoop(const std::string& path, int64_t* start, int64_t* end);

}  // namespace paper_cut
}  // namespace pce
