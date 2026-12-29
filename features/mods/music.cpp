// The music of the mods: mods/NAME/music/TRACK.ogg (or .opus, .mp3, .flac, .wav) plays wherever the game plays that track, and
// mods/NAME/music/battle/TRACK.ogg, too. The names, and what happens with a file named after no track, are those of the
// player's own music folder (features/soundtrack).
#include <stdio.h>

#include <algorithm>
#include <system_error>

#include "mods.h"
#include "port/music_files.h"
#include "port/safe_path.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const size_t FILES_MAX = 512;                // of a mod
const uintmax_t SIZE_MAX_MUSIC = 96u << 20;  // of a file

}  // namespace

std::vector<stdfs::path> FindMusic(const Mod& mod) {
    std::vector<stdfs::path> found;
    int leftOut = 0;
    for (const char* const folder : {"music", "music/battle"}) {
        std::error_code error;
        for (stdfs::directory_iterator it(mod.folder / folder, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
            std::error_code ignored;
            if (it->is_directory(ignored) && !it->is_symlink(ignored)) {
                continue;
            }
            const std::string name = it->path().filename().u8string();
            if (it->path().extension() == ".loop" || it->path().extension() == ".txt") {
                continue;  // (read with the file that it belongs to, or somebody's notes)
            }
            const bool isGood = it->is_regular_file(ignored) && !it->is_symlink(ignored) && portPathPlain(name.c_str()) && portMusicFileExt(name.c_str()) >= 0 &&
                                it->file_size(ignored) <= SIZE_MAX_MUSIC && found.size() < FILES_MAX;
            if (isGood) {
                found.push_back(it->path());
            } else {
                leftOut++;
            }
        }
    }
    std::sort(found.begin(), found.end());
    if (leftOut > 0) {
        fprintf(stderr, "[mods] %s: %d files in music are left out\n", mod.name.c_str(), leftOut);
    }
    return found;
}

}  // namespace mods
}  // namespace pce
