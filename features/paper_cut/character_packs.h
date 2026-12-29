#pragma once
// Character packs: what the start of the settings, the status bar, the menus and the sounds have to do with them (character_packs.cpp).
#include <stdint.h>

#include <memory>
#include <vector>

namespace pce {
namespace paper_cut {

/** Finds the packs in the player's folder "mods", once, before anything asks for one. The settings have to be loaded. */
void ReadCharacterPacks();

/** Runs `run` with `path` as the folder of the player's files for Paper Cut's code, on this thread only. */
void WithUserPath(const char* path, void (*run)());

}  // namespace paper_cut
}  // namespace pce

namespace linked {

struct Picture;

/** The pack that is worn by Mario (`place` 0) or by the partner 1 to 7, who is there himself; -1: none. */
int GetWornPack(int place);
/** Its face for the status bar and the partners' lists, FACE_SIZE pixels wide and high (linked_face_icon.h). False: it has none. */
bool ReadPackFace(int pack, std::vector<uint8_t>* rgba);
/** Its figure in a menu at this frame of standing or walking. Null while it is being read, or when it has no such motion. */
std::shared_ptr<const Picture> GetPackMenuPicture(int pack, int place, bool isWalking, float frame);

}  // namespace linked
