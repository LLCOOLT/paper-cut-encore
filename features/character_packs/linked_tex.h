#pragma once
// Linked Game Texture Packs manager: organizes user-supplied HD texture packs
// under <save>/textures/{pm64,spm,ss}/ (folders or .zip archives), with per-pack enable/disable state.

#include <string>
#include <vector>

namespace pce {
namespace character_packs {

enum TexGame { TEX_GAME_PM64 = 0, TEX_GAME_SPM = 1, TEX_GAME_SS = 2, TEX_GAME_COUNT = 3 };

struct LinkedTexPack {
    TexGame game = TEX_GAME_PM64;
    std::string name;
    std::string path;
    bool isZip = false;
    bool enabled = true;
};

void RescanLinkedTex();
int GetLinkedTexCount();
int GetEnabledTexCount(TexGame game);
std::vector<LinkedTexPack> GetLinkedTexPacks();
void OpenLinkedTexPage();

}  // namespace character_packs
}  // namespace pce
