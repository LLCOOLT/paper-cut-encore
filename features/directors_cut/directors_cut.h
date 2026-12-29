#pragma once
// The badges that were cut, for the badge folder in Rogueport's plaza.

#include <string>
#include <vector>

namespace pce {
namespace directors_cut {

/** Gives them rows in the item table, whether it is on or not: Mario may have bought one while it was. */
void AddBadges();
/** Writes their names and what they do. The game's texts must be there. */
void WriteTexts();
/** The ones for sale now: those Mario doesn't have, while Director's Cut is on. */
std::vector<std::string> GetStock();
/** Whether the item is one of them, and Director's Cut is on: the badge draft offers it then too. */
bool IsOffered(const char* item);

}  // namespace directors_cut
}  // namespace pce
