#pragma once
// The game's data changed by a mod's text files: mods/NAME/patches/*.txt, one change in a line, as Paper Cut's mods have them
// (port/data_patch.h). The tables and their fields are this game's, listed in patch_tables.cpp:
//
//   items[ITEM_USE_KINOKO].price = 3
//   units[kuriboo].hp = 10
//   attacks[WEAPON_NAME].power[0] = 4
//   shops[gor_01_goods_list/ITEM_USE_KINOKO].price = 2
//
// The game reads its tables from files again and again; each time the changes are made in the copy that it has just loaded.
// When a mod is turned on or off, what is loaded gets the game's own values back first.

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace mods {

struct Mod;

/** Reads the patches of the mods that are on, and changes the tables that are loaded. At the start and after a change of the list. */
void ReadPatches();
/** A loaded table is used from a copy from now on: what the patches changed is put back there. */
void MoveTable(const void* from, size_t size, void* to);
/** The number of lines in a mod's patches that say something, and what they change, for the list of mods. */
std::vector<std::string> GetPatchTargets(const Mod& mod);
/** The first line of the mod that couldn't be used, with its file and number; empty: all could so far. */
std::string GetPatchProblem(const std::string& mod);
/** The value of a place in the tables that are loaded now, as text; empty: no such place. For checks. */
std::string PeekPatch(const std::string& target);

// For patch_tables.cpp.

enum PatchKind { PATCH_WHOLE, PATCH_SIGNED, PATCH_REAL, PATCH_TEXT };
struct PatchField {
    const char* name;
    const char* other;  // what Paper Cut's tables call it, or null
    u32 offset;
    u32 size;
    int count;  // more than one: it needs an index
    PatchKind kind;
};
/** How a table lies in its file. */
enum PatchShape {
    PATCH_ROWS,     // one after the other
    PATCH_GROUPS,   // the same, but only the first row of a list has the list's name: "LIST/ROW"
    PATCH_LISTS,    // rows of a name and a list, which ends with a row without a name: "LIST/ROW"
    PATCH_SYMBOLS,  // each list has a name of its own in the file: "LIST/NUMBER"
};
struct PatchTable {
    const char* name;
    const char* other;
    const char* file;    // a part of the path of the files that have it
    const char* symbol;  // its name there, or how the names of its lists begin
    PatchShape shape;
    u32 size;                 // of a row
    std::vector<u32> names;   // where a row has its names
    int second;               // where it has the second part of its name ("SHOP/ITEM"); -1: nowhere
    const char* ending;       // what its names end with: "ENEMY_KURIBOO_DEFENCE" is also "kuriboo"; or null
    std::vector<PatchField> fields;
};
const std::vector<PatchTable>& GetPatchTables();

/** For who makes a mod: the names of the rows in the tables that are loaded now, by the table's name. Main thread. */
std::map<std::string, std::set<std::string>> GetRowNames();

/** This game's name for one of the GameCube version's ("ITEM_MUSHROOM"); empty: none like it. */
std::string FromGameCubeName(const std::string& name);

}  // namespace mods
}  // namespace pce
