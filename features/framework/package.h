#pragma once
// The folders in features/: modes, options and their texts. See docs/FEATURES.md.

#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace features {

/**
 * What a feature's options.txt says of one option. Every value is a number: a switch is 0 or 1, a choice its place. A button
 * has none: something happens when it is chosen (OnButton in kit.h, or the script's function of the option's name).
 */
struct Option {
    enum Kind { KIND_SWITCH, KIND_CHOICE, KIND_NUMBER, KIND_BUTTON };
    std::string key;    // "FOLDER.NAME", as the settings file and the scripts call it
    std::string label;  // of its name in the texts; "LABEL_ABOUT" explains it
    Kind kind;
    std::vector<std::string> choices;  // their names; the label of each is the option's with "_NAME" after it, in capitals
    int minimum, maximum, step;
    int standard;  // the value when the player has set none
};

struct Package {
    std::string id;  // the folder's name, which is also the namespace of its scripts
    // From mode.txt; without one these are empty, and the feature is no mode.
    std::string modeTitle, modeAbout, modeScript;
    bool isListed = true;  // among the modes of the options menu; "listed = no" for one that begins elsewhere
    // From options.txt; the script is empty when the options need none.
    std::string group;  // the page of the options menu, one of GROUPS
    std::string optionsTitle, optionsScript;
    std::vector<Option> options;
};

/** The pages of the options menu, in order. */
const char* const GROUPS[] = {"adventure", "helpers", "battle", "extras", "multiplayer", "display", "audio",
                              "controls", "accessibility", "saves", "tools", "general"};

/** The packages of the features that are ready (ready.h): what menus, scripts and tests go through. */
const std::vector<Package>& GetPackages();
/** Every package. The first call makes the folder readable for the game as "features:/" and reads the descriptions. */
const std::vector<Package>& GetAllPackages();
/** `text` in capitals, as labels are written. */
std::string ToCapitals(std::string text);
const Package* FindPackage(const std::string& id);

/** Reads the texts of all packages: English first, then what there is in the game's language. */
void LoadTexts();
/** Gives the label another text. */
void SetText(const std::string& label, const std::u16string& text);
/** The same for a text as it stands in a text file: shown, the character picked in Mario's place has his name in it. */
void SetFileText(const std::string& label, const std::u16string& text);
/** Takes it back: the label is the game's own again. */
void ClearText(const std::string& label);
std::u16string ToWide(const std::string& text);
/** The text with this label, or null. It stays where it is for as long as the program runs. */
const std::u16string* FindText(const char* label);

}  // namespace features
}  // namespace pce
