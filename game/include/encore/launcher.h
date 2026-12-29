#pragma once
// What the window before the game (host/src/launcher.cpp) shows of the features: their options, its texts and the news. It has
// no part of the game itself in it, which does not run yet. All texts are UTF-8. features/launcher/launcher.cpp

#include <string>
#include <vector>

namespace pce {
namespace launcher {

struct Setting {
    std::string key, name, about;
    std::vector<std::string> values;  // as the player reads them, in the order of the option's values
    int chosen;                       // the place in `values`
    int defaultValue = 0;             // default place in `values`
};
struct Group {
    std::string name;
    std::vector<Setting> settings;
};
struct LinkedGameInfo {
    std::string id;
    std::string title;
    std::string path;
    std::string status;
    std::string about;
    std::string error;
    bool linked = false;
    bool missing = false;
    bool acceptsFile = false;
    bool acceptsFolder = false;
    std::string fileFilter;
    std::vector<std::string> candidates;
};

/** Reads the texts. The save folder has to be known, as the settings are in it. */
void Load();
std::string GetText(const std::string& label);
std::vector<Group> GetGroups();
/** Writes the setting down. False: it can't be written. */
bool Choose(const std::string& key, int value);
/** Resets all non-button settings in one group (by displayed name) or all groups back to defaults. */
void ResetGroup(const std::string& groupName);
void ResetAll();
/** Lists all linkable games (PM64, SPM, Sticker Star, GC TTYD audio, Color Splash & Origami King OSTs). */
std::vector<LinkedGameInfo> GetLinkedGames(const std::string& dataFolder);
/** Validates and persists a linked game path (file or folder). */
bool LinkGame(const std::string& id, const std::string& path, std::string* outError);
/** Removes a linked game entry. */
bool UnlinkGame(const std::string& id);
/** What is new in this version, one paragraph for each thing; empty if nothing is written about it. */
std::string GetNews();

}  // namespace launcher
}  // namespace pce
