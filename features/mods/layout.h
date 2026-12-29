#pragma once
// What among some files is a mod: the names alone say it, so that a folder, an archive and a list of files are read alike.

#include <string>
#include <vector>

namespace pce {
namespace mods {

enum FoundKind {
    FOUND_MOD,
    FOUND_PICTURES,         // a texture pack: only "textures" with pictures
    FOUND_LOOSE_PICTURES,   // pictures and nothing else, without a folder "textures" around them
    FOUND_LANGUAGE,         // a language pack for the menus: lang/pack.txt
    FOUND_CHARACTER,        // a character pack: character.txt
};

struct Found {
    std::string root;  // the folder in which it is, with a '/' behind it, or empty
    FoundKind kind;
};

/**
 * The mods among these files (paths with '/'). Each is the folder around mod.json, or around "romfs", "texts", "maps",
 * "patches", "sounds", "music", "lua", "lib", "creations" or "textures" with their files; "romfs" may be some folders down. The
 * outermost folder counts, and several beside each other are several mods.
 */
std::vector<Found> FindMods(const std::vector<std::string>& paths);

/** Whether something among these files changes the console's program: patches, or parts of it in a folder "exefs". */
bool HasProgramCode(const std::vector<std::string>& paths);

/** Whether they are a mod of the GameCube version: its disc's files or its patches, which nothing here can use. */
bool IsForGameCube(const std::vector<std::string>& paths);

}  // namespace mods
}  // namespace pce
