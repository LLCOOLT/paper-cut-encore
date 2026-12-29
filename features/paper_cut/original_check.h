#pragma once
// For the tests of the original's rules.

#include <string>

/** Writes a part of the game's tables, with the rules that are on in it, into the log: "price", "weapon", "crowd", "shop", "units". */
void pce_SayOriginal(const std::string& kind, const std::string& name);
void pce_SayShop(const char* name);
