#pragma once
// The player's mods. Each is a folder, or a .zip or .ttydmod file, in "mods" beside the program (or where PCE_MODS says; on a phone,
// and where the program's own folder can't be written, beside the saves):
//
//   mods/NAME/romfs/...      files in the place of the game's own, under the same names; also with other folders around
//                            "romfs", as mods for the console and for emulators come
//   mods/NAME/texts/*.txt    texts by their labels, for every language; texts/fr/*.txt or texts/en-US/*.txt for one
//   mods/NAME/maps/MAP.txt   things to put into a room, and changes to its own
//   mods/NAME/scripts/MAP.as what happens in a room, in the language of the game's own scripts (scripts.cpp)
//   mods/NAME/patches/*.txt  numbers and names in the game's own tables (patches.h)
//   mods/NAME/sounds/*       short sounds by the game's names for them (sounds.cpp)
//   mods/NAME/music/*        music by the game's names for it (soundtrack)
//
// The upper mod in the list wins where two change the same. The list may change while the game runs (Refresh): what is loaded
// again after that is the new list's.

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace mods {

/**
 * A translation of the game into a language of its own, by the mod's "translation.txt": lines "name = Português (Brasil)", "code = pt-br"
 * (the menus' language with it), "over = es-ES" (the game's language in whose place it is, English without it), "credits = ...".
 * Such a mod counts only while its language is the chosen one.
 */
struct Translation {
    std::string name, code, over, credits;
    bool isGuessed = false;  // no translation.txt: a "romfs" that has nearly all the texts of one language, which counts as every mod does
};

struct Mod {
    Translation translation;
    std::string name;  // its folder's or file's in the mods folder
    std::filesystem::path folder;  // where its files are: of a .zip, where they were unpacked to
    std::string problem;           // why nothing of it can be read; empty: all is well
    bool isOn = true;
    bool changesProgram = false;  // it has patches for the console's program, which mean nothing here
    // The files of its "romfs": the path in small letters, and where the file is.
    std::map<std::string, std::filesystem::path> files;
    int textCount = 0;
    int thingCount = 0;
    int pictureCount = 0;  // of its folder "textures"
    int patchCount = 0;    // lines of its patches
    int conflictCount = 0;  // files that a mod above it changes, too
};

/** The folder "mods". A folder in it whose name begins with a '.' is no mod. */
std::filesystem::path GetModsFolder();
/** The player's texture packs that are no mod: the folder "textures" of the save folder. */
std::filesystem::path GetTexturesFolder();

/** What a folder of the mods folder holds now, whether it is in use or not. */
Mod ReadMod(const std::string& name);
/** The mods in their order, as the game uses them now. Any thread may ask first; an older list stays valid. */
const std::vector<Mod>& GetMods();
/** The mods that are turned on and are translations, with their folder's or file's name first. Reads the folders. */
std::vector<std::pair<std::string, Translation>> FindTranslations();
/** The mod whose translation counts from now on; empty: none. True: it was another. The caller calls Refresh() while the game runs. */
bool ChooseTranslation(const std::string& mod);
/** Whether the player has mods on. */
bool AreModsUsed();
/** Whether anybody has asked for the list yet. */
bool IsListRead();
/** Another number each time the list that the game uses was read. */
int GetListNumber();
/** Reads the list again, and gives the game what changes at once; files count when the game reads them next. Main thread. */
void Refresh();
/** For the start of the program: `function` is called in each Refresh, after the list is the new one. */
void OnRefresh(void (*function)());
/**
 * How many files of the mod the game took from somewhere else than it would now, and keeps until it starts again: what it reads
 * once at its start. Main thread.
 */
int CountKeptFiles(const Mod& mod);
/** A file of the mod that the game got its own in place of, since it is damaged, and why; empty: none so far. */
std::string GetBrokenFile(const std::string& mod);

/** Shows the game a file that a feature has made, under a name among its own: "map/field/NAME.bfres". Any thread. */
void AddMadeFile(const std::string& name, const std::filesystem::path& file);

/** The list as it will be at the next start. */
struct Entry {
    std::string name;
    bool isOn;
};
/** What the menu says of several mods: "A, B and 3 more". */
std::u16string JoinNames(const std::vector<std::string>& names);
std::vector<Entry> GetNextList();
/** As it was written last, also with mods that aren't there any more; those it doesn't have yet stand at its end. */
std::vector<Entry> GetWrittenList();
bool SetNextList(const std::vector<Entry>& list);
/** False: the list is there, but another program holds it or the disk fails. No mod is used then, and the list isn't written. */
bool CanReadList();

/** The lines of a text file of a mod, without comments (#) and empty ones. */
std::vector<std::string> ReadModFile(const std::filesystem::path& file);

/** The mod's music files, by their names (music.cpp). */
std::vector<std::filesystem::path> FindMusic(const Mod& mod);

/**
 * The mods' pictures as they are now, in the textures that are loaded, too (textures.cpp). With `readsAgain` also those whose
 * file may have changed. Main thread.
 */
void RefreshPictures(bool readsAgain = false);

/** Gives the texts of the mods to the message system (texts.cpp), when it is time to. */
void ApplyTexts();
/** Reads the text files again and returns the number of texts. */
int ReadTextsAgain();
/** Only those texts of the options menu that the mods have for another language than the game's. */
void ReadMenuTexts(const std::string& language);
/** How often the texts were read: what somebody else has put in their place before is gone when it changes. */
int GetReadCount();
/** The tag of a text as the text files write it, and the other letters that need it. The opposite of reading a line. */
std::string WriteText(const u16* text, size_t count);
/** The text files a mod has for a language: those for every language first. */
std::vector<std::filesystem::path> FindTextFiles(const Mod& mod, const std::string& language);

/** For who makes a mod: the names of the sounds that the game has played since its start, sorted (sounds.cpp). Any thread. */
std::vector<std::string> GetHeardSounds();
/** The names of the rooms (new_rooms.cpp). */
std::vector<std::string> GetRoomNames();

/** Puts the things of the mods into the room, when a new one was entered (rooms.cpp). In every frame. */
void UpdateRooms();

}  // namespace mods
}  // namespace pce
