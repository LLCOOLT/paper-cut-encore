#pragma once
// Skins: other pictures for the pieces of paper that a character is made of, from the player's folder "skins".

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>

#include "wardrobe.h"

namespace pce {
namespace wardrobe {

struct Skin {
    std::string folder;  // its name, by which the player's choice knows it
    std::string name, author;
    std::string who;     // whose skin it is, such as "koops"
    std::map<std::string, std::filesystem::path> pictures;  // by "file/texture" in small letters
};

/** The skin the player has chosen for a character, or null. Any thread may ask. */
std::shared_ptr<const Skin> GetSkin(const char* who);
/** Notes what is chosen in Paper Cut's Wardrobe for the partners. On the game's own thread. */
void TakeSkinChoices();
/** The chosen skins' folders, by character; those without one are not named. */
std::map<std::string, std::string> GetSkinChoices();
/** Chooses them all, and the game's own pictures for characters that are not named. */
void SetSkinChoices(const std::map<std::string, std::string>& choices);
/** The skin's picture for one of the game's, or null. `skin` may be null. */
const std::filesystem::path* FindSkinPicture(const Skin* skin, const Image& image);

/**
 * A name out of a file, fit to be shown: without control characters, which the game's messages would take for tags, and not
 * longer than a line.
 */
std::string ToName(const std::string& text);

/** Calls `run` with each picture of a character that is loaded, as the game has it; an empty name: of all characters. */
void ForEachOwnPicture(const std::string& who, const std::function<void(const Image& image)>& run);

}  // namespace wardrobe
}  // namespace pce
