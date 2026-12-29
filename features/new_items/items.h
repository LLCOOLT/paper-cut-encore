#pragma once
// What the parts of this folder share: rows added to the game's item table, and badges that stand for others.

#include <string>
#include <vector>

#include "wld/fld/item/data.h"

namespace pce {
namespace new_items {

const char PREFIX[] = "PCE_";
const s32 MAX_GRANTS = 4;

struct Badge {
    std::string id;     // begins with PREFIX
    std::string look;   // the badge of the game whose picture it has
    std::string label;  // of its name; "LABEL_ABOUT" explains it
    std::vector<std::string> grants;  // the badges of the game it stands for
    s32 bp;
    s32 price;
    bool hasMenuText = false;  // "LABEL_MENU" explains it in the Start menu
};

/** Adds the badge to the game's items, or changes the one of the same id. False: there is no room, or no such look. */
bool PutBadge(const Badge& badge);
/** Adds a dish. The weapon of a battle has the dish's id as its name. */
bool PutDish(const char* id, const char* look, const std::string& label, s32 hp, s32 fp, s32 price);
/** Adds the thing that stands for a partner to be found in an open world; `label` is the partner's name. */
bool PutPartner(const char* id, const std::string& label);
/** A thing with the picture of the item `look` that is no item of the game: what happens as Mario gets it is another's part. */
bool PutThing(const char* id, const char* look, const std::string& label, const std::string& about);
/** The same for a thing that has words of its own about it. */
bool PutPartner(const char* id, const std::string& label, const std::string& about);
/** Makes the game find the rows that were put since the last call. */
void Refresh();

/** The number of an item of the game in its table; -1 for none and for a new one. */
s32 GetGameIndex(const std::string& id);
/** The id of the item of the game with this number, or an empty string. */
std::string GetGameId(s32 index);
const wld::fld::data::ItemData* GetRow(const std::string& id);
/** The item's name in the game's language. */
std::u16string GetName(const std::string& id);
std::u16string GetNames(const std::vector<std::string>& ids, const char16_t* between);
/** Whether a badge of the game can be made part of another badge. */
bool IsUsable(const std::string& id);
/** What a badge costs in BP that stands for all of these: their sum, one less for each past the first. */
s32 GetBp(const std::vector<std::string>& grants);
/** What a new badge of `bp` costs, as in Paper Cut. */
s32 GetPrice(s32 bp);

// badges.cpp
void AddBadges();
/** The new badges that are for sale now. */
std::vector<std::string> GetStock();
/** Takes what was changed on Paper Cut's badge maker page. In every frame. */
void TakeMadeBadges();
void OpenList();
/** Writes the texts of the badges the player made. Once, when the game's texts are loaded. */
void WriteTexts();
/** The descriptions of the Start menu, each frame: written again in another language. */
void WriteMenuTexts();

// dishes.cpp
void AddDishes();
/** What Zess T. can cook, the new dishes among it. One ingredient: `second` is empty. */
struct Recipe {
    std::string first, second, dish;
};
/** Her recipes, as she has them before or after she learned to cook with two ingredients. None while she isn't there. */
std::vector<Recipe> GetRecipes(bool hasLearned);

// folding.cpp
bool IsFolded(const std::string& id);
bool CanWearFolded(const std::string& id);
/** Why a badge can't be worn now, in Paper Cut's words (UTF-8); empty when it can (the badge points are the game's own matter). */
std::string GetWearRefusal(const std::string& id);
void RestoreFolded();
void OpenFolding();
/** Writes the texts of the folded badges Mario has. */
void WriteFoldedTexts();

}  // namespace new_items
}  // namespace pce
