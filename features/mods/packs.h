#pragma once
// The texture packs in the folder "textures" of the save folder: each folder and each .zip in it is one, and the pictures that lie
// there loose. A pack.json in a pack may give its name, author, description and a picture of it ("thumbnail"), as in Paper Cut.

#include <filesystem>
#include <string>
#include <vector>

namespace pce {
namespace mods {

struct Pack {
    std::string id;                // its name in the textures folder; empty: the loose pictures
    std::filesystem::path folder;  // where its pictures are: of a .zip, where they were unpacked to
    bool isOn = true;
    std::string name, author, description;
    std::filesystem::path thumbnail;  // empty: it has none
    std::string problem;              // why nothing of it can be read
    int count = 0;                    // of its pictures
};

/** The packs that are there, the ones that win first: the loose pictures, then the packs in the player's order. Any thread. */
std::vector<Pack> ReadPacks();
/** Turns a pack over (step 0), or moves it by `step` among those that ReadPacks gives. The pictures follow with RefreshPictures. */
void ChangePack(const std::string& id, int step);

/**
 * A pack's picture in the form that the graphics card reads as it is, which takes a quarter of the memory. False: there is none yet;
 * it is made on another thread and kept in the save folder's cache. Any thread.
 */
bool ReadPacked(const std::filesystem::path& file, struct Picture* picture);
/** The files whose packed form is there since the last call. */
std::vector<std::filesystem::path> TakePacked();

}  // namespace mods
}  // namespace pce
