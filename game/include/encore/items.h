#pragma once
// New items and badges (features/new_items). A new badge does what one or several of the game's badges do: these tell
// the places that look for a badge among those worn what the new ones stand for. Main thread only.

#include "types.h"

namespace fs {
class ElfFile;
}

/** The game's item table has been loaded: adds the new items to it. Before anything looks an item up. */
void pce_AddItems(fs::ElfFile* file);
/** The game's battle weapons are in their table: adds those of the new items. */
void pce_AddItemWeapons();
/** Whether the row `index` of the item table is a new item. Its number may be another one the next time. */
bool pce_IsNewItem(s32 index);
/** The icon of the game that stands in for an own one (features/new_items/own_icons.h); any other name as it is. */
const char* pce_GetIconLook(const char* name);
/** An icon was looked up, and the game was told this texture for it. */
void pce_NoteIcon(const char* name, const char* texture);
/** A model gets the texture of that name (null: that of the last icon). `ref`, a nn::g3d::TextureRef, becomes the own picture's. */
void pce_PutOwnIcon(const char* texture, void* ref);
/** A file was read into the pouch: makes the new badges it has known again. */
void pce_PouchLoaded();

/** The badges of the game that the new badge `id` stands for; 0 and nothing for any other item. */
s32 pce_GetBadgeGrants(const char* id, const char* const** grants);
/** How many of the game's badge `id` the new badges Mario wears stand for. */
s32 pce_CountGrantedBadges(const char* id);
/**
 * What a move costs by Paper Mario 64's badges (features/paper_cut/linked_items.cpp): that game's own price, however many of the
 * game's badge `id` they stand for. Takes them off `count` and returns the FP to add. `isTripleDip`: for three items in a turn.
 */
s32 pce_TakeLinkedBadgeFp(const char* id, bool isTripleDip, s32* count);
/** A dish of Paper Mario 64's that the recipe log lists after the game's own (features/paper_cut/linked_items.cpp). */
bool pce_IsLinkedDish(const char* id);
/** Mario has had it. */
bool pce_IsLinkedDishCooked(const char* id);
/** Whether the new badges Mario wears stand for one of the kind (ITEM_KIND_BADGE_*). */
bool pce_HasGrantedKind(s32 kind);
/** The BATTLE_BADGE_* flags of the new badges Mario wears. */
u32 pce_GetGrantedBattleFlags();
/** False: the badge can't be worn with those Mario wears now. */
bool pce_CanWearBadge(const char* id);
