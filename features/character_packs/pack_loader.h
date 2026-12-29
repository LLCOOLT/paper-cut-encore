#pragma once
// User-supplied Character Packs loader: parses pack.ini (and TTYD character.txt fallback),
// validates safe relative paths, decodes PNG sprite sheets via pce::mods::ReadPicture (cross-platform WIC/zlib),
// and renders animated frames/portraits through pce::hud::Canvas::image. No copyrighted assets bundled.

#include <memory>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace character_packs {

struct PackFrame {
    int width = 0;
    int height = 0;
    u64 cacheId = 0;
    std::shared_ptr<const std::vector<u8>> rgba;
};

struct CharacterPack {
    std::string id;
    std::string name;
    std::string author;
    std::string version;
    std::string description;
    std::string base;           // mario, luigi, peach, bowser, or partner name
    std::string folderPath;     // UTF-8 directory on disk
    std::string sheetRelPath;   // relative PNG path inside pack
    int frameWidth = 0;
    int frameHeight = 0;
    int frameCount = 1;
    float fps = 6.0f;
    bool smooth = false;        // false = crisp nearest-neighbor pixel art
    bool isLoaded = false;
    std::string error;
    std::vector<PackFrame> frames;
};

void RescanPacks();
int GetPackCount();
int GetLoadedPackCount();
bool IsPackActive();
std::string GetActivePackId();
std::string GetActivePackName();
std::string GetActivePackBase();
bool SelectPack(const std::string& id);
void OpenChoosePackPage();
void StartImportPackFolder();

}  // namespace character_packs
}  // namespace pce
