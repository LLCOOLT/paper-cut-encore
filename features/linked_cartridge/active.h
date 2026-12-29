#pragma once
// Live runtime access to the linked Paper Mario 64 cartridge, cached RGBA sprite/animation/icon extraction
// (ready for hud::Canvas::image), SBN soundbank metadata, N64 save detection, and Rowf's parcel.
// Safe null-checked no-ops when no cartridge is linked. Main thread for extraction/cache calls.

#include <stdint.h>

#include <memory>
#include <string>
#include <vector>

#include "cartridge.h"
#include "save_reader.h"
#include "sprites.h"

namespace pce {
namespace linked_cartridge {

/** Ready-to-blit straight-alpha RGBA image buffer compatible with hud::Canvas::image. */
struct SpriteFrame {
    int width = 0;
    int height = 0;
    std::shared_ptr<const std::vector<uint8_t>> rgba;
    uint64_t cacheId = 0;
};

/** Thread-safe snapshot of the active linked cartridge, or null when unlinked or still loading. */
std::shared_ptr<const cartridge::Cartridge> GetActiveShared();
/** Raw pointer to the active cartridge for the current main-thread call; null when unlinked. */
const cartridge::Cartridge* GetActive();
/** True when a verified cartridge is loaded in memory. */
bool IsActive();
/** Monotonic generation counter bumped whenever the active cartridge changes. */
uint32_t GetGeneration();

/** Replaces the active cartridge (passing null clears all cached sprites/icons). */
void SetActiveCartridge(std::shared_ptr<const cartridge::Cartridge> cart);

/** Cached unpacked character sprite by NPC sprite archive index; null when unlinked or invalid. */
const cartridge::Sprite* GetSprite(int spriteIndex);
/** Extracts a single picture from an NPC sprite into an RGBA frame ready for hud::Canvas::image. */
bool GetSpritePicture(int spriteIndex, int pictureIndex, int palette, SpriteFrame* out);
/** Composites the current AnimationPlayer frame of `spriteIndex` into a single RGBA buffer. */
bool ComposeSpriteFrame(int spriteIndex, const cartridge::AnimationPlayer& player, int palette, SpriteFrame* out);
/** Extracts a 32x32 CI4 item/badge icon at `offset` in the icon archive (`paletteVariant` 0 or 1). */
bool GetIconFrame(uint32_t offset, int paletteVariant, SpriteFrame* out);

/** Reads SBN audio archive metadata (never bundles copyrighted audio). */
bool GetSoundbankInfo(cartridge::SoundbankInfo* out);
/** Decodes a Latin/ASCII message from the linked ROM; empty string when unavailable. */
std::string GetMessageUtf8(uint32_t msgId, int lang = 0);
/** Reads the entries of PM64's tables of moves and items. */
bool GetMoveRecord(int index, cartridge::MoveRecord* out);
bool GetItemRecord(int index, cartridge::ItemRecord* out);

// --- N64 save detection and Rowf's parcel ---
bool IsSaveFound();
uint32_t GetOwnedBadgeMask();
int GetOwnedBadgeCount();
bool IsRowfParcelActive();
bool IsRowfBadgeClaimed(int saveSlot, int badgeIndex);
void MarkRowfBadgeClaimed(int saveSlot, int badgeIndex);
/** The file in place `to` is a copy of the one in `from` from now on, or a new one for -1. */
void MoveRowfClaims(int from, int to);
void StoreSaveResult(bool found, uint32_t ownedMask);
void ForgetSave();

}  // namespace linked_cartridge
}  // namespace pce
