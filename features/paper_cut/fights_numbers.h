#pragma once
// The GameCube game's numbers for this game's enemies, and the battles of a place, for the files of this folder that begin
// with "fights_". Paper Cut's own code counts enemies, this game names them.

#include <string>
#include <vector>

namespace pce {
namespace enemy_maker {

/** The name of the enemy with this number in its label ("kuriboo"), "" when there is none (enemy_maker.cpp has the list). */
const char* GetKindTag(int number);

}  // namespace enemy_maker

namespace fights {

/** The number of the enemies whose label has this name, 0 when the GameCube game has none like them. */
int GetKindNumber(const std::string& tag);

/** One battle of a place, as the game's table has it. */
struct Group {
    std::string name;
    std::vector<std::string> kinds;  // its enemies, by the game's own names for them
    int index;                       // its place in the table
    bool isOrdinary;                 // met by chance and run from: no boss, no lesson, nothing arranged
};

/**
 * The battles of a place ("tik"), read when it is first asked for. That has to wait while a battle or a change of maps is
 * on: then there are none yet, and the next question reads them.
 */
const std::vector<Group>& GetGroups(const std::string& place);

/** Copies `text` into `out`, cut between two letters where it is too long. */
void Copy(const std::string& text, char* out, int size);

}  // namespace fights
}  // namespace pce
